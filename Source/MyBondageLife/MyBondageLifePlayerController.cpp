
// Copyright Epic Games, Inc. All Rights Reserved.

#include "MyBondageLifePlayerController.h"

#include "Components/VerticalBoxSlot.h"
#include "Components/VerticalBox.h"

#include "UI/MyBondageLifeQuestPanelWidget.h"

#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"

#include "Core/MyBondageLifeQuestCatalog.h"



#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "HAL/IConsoleManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/WidgetComponent.h"






#include "Components/GridSlot.h"
#include "Misc/Guid.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/Slider.h"
#include "Components/LightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/GridPanel.h"
#include "Components/PanelSlot.h"
#include "Components/RichTextBlock.h"
#include "Engine/DataTable.h"
#include "Camera/CameraComponent.h"


#include "Components/CapsuleComponent.h"
#include "Camera/CameraActor.h"


#include "Network/MyBondageLifeRoomSubsystem.h"
#include "Core/MyBondageLifeFurnitureBase.h"
#include "Core/MyBondageLifeSeatBase.h"
#include "Core/MyBondageLifeDoor.h"

#include "Components/AudioComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

#include "Core/MyBondageLifeAccountSubsystem.h"
#include "Core/MyBondageLifeOutfitCatalog.h"
#include "Core/MyBondageLifeRestraintCatalog.h"
#include "Core/MyBondageLifeHandItemCatalog.h"
#include "Core/Garbler/MyBondageLifeGarbler.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/InputSettings.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/PlayerState.h"
#include "InputMappingContext.h"
#include "MyBondageLife.h"
#include "UI/MyBondageLifeRuleWidgets.h"
#include "UI/MyBondageLifeRuleDetailPanelWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Animation/AnimMontage.h"
#include "UI/MyBondageLifeEmoteWidgets.h"
#include "UI/MyBondageLifeRemoteWidgets.h"
#include "Core/MyBondageLifeEmoteCatalog.h"
#include "UI/MyBondageLifeSitHintWidget.h"
#include "UI/MyBondageLifeQTEWidget.h"
#include "MyBondageLifeCharacter.h"
#include "Network/MyBondageLifeSessionSubsystem.h"
#include "UI/MainSceneWidget.h"
#include "UI/MyBondageLifeChatWidget.h"
#include "UI/MyBondageLifeMessageWidgets.h"
#include "UI/MyBondageLifeMainHudWidget.h"
#include "UI/MyBondageLifeHudEntryWidget.h"
#include "UI/MyBondageLifeHudButtonWidget.h"
#include "UI/MyBondageLifeRestraintStatusWidget.h"
#include "UI/MyBondageLifeFriendListWidget.h"
#include "UI/MyBondageLifeGameMenuWidget.h"
#include "UI/MyBondageLifeHostInfoWidget.h"
#include "UI/MyBondageLifeLoginWidget.h"
#include "UI/MyBondageLifeNameplateLayer.h"
#include "UI/MyBondageLifePlayerInfoWidget.h"
#include "UI/MyBondageLifeWardrobeWidget.h"
#include "UI/MyBondageLifeUIStyle.h"
#include "UI/MyBondageLifeHandItemHudWidget.h"
#include "UI/MyBondageLifeSettingsWidget.h"
#include "Core/MyBondageLifeLocalSettings.h"
#include "Core/MyBondageLifeAudioSubsystem.h"
#include "UI/MyBondageLifeWardrobeButtonWidget.h"
#include "UI/MyBondageLifePlayerInfoEntryWidget.h"

#include "Core/MyBondageLifeHairCatalog.h"

#include "Core/MyBondageLifeRoomBgmActor.h"
#include "Core/MyBondageLifeRoomLightActor.h"
#include "Core/MyBondageLifeBgmCatalog.h"
#include "UI/MyBondageLifeBgmListWidget.h"

#include "AssetRegistry/AssetRegistryHelpers.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Blueprint.h"

#include "Components/PrimitiveComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "UI/MyBondageLifeLibidoShake.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

#include "Components/StaticMeshComponent.h"
#include "Components/MeshComponent.h"


namespace { static FString ApplyLibidoStutter(const FString& InText, float Libido); }


namespace
{
	/** Z orders, low to high, so the layers stack predictably. */
	constexpr int32 NameplateZOrder = 5;
	constexpr int32 LoginZOrder = 10;
	constexpr int32 MenuZOrder = 10;
	constexpr int32 HostInfoZOrder = 40;
	constexpr int32 ChatZOrder = 45;
	constexpr int32 PlayerInfoZOrder = 46;
	constexpr int32 FriendListZOrder = 47;
	constexpr int32 GameMenuZOrder = 150;

	/** OOC chat is identified by the same * / : markers as the CantOOC rule. */
	bool IsOOCMessage(const FString& Text)
	{
		return Text.Contains(TEXT("*")) || Text.Contains(TEXT(":"))
			|| Text.Contains(TEXT("\uFF0A")) || Text.Contains(TEXT("\uFF1A"));
	}
}

AMyBondageLifePlayerController::AMyBondageLifePlayerController()
{
	// Keep a hard reference so the cooker includes the traction visual and its dependencies.
	static ConstructorHelpers::FClassFinder<AActor> ChainCable(TEXT("/Game/FunctionActor_BP/Chain/ChainCable"));
	ChainCableClass = ChainCable.Class;
}

// ---------------------------------------------------------------------------
// Login screen
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::ShowLogin()
{
	if (!IsLocalPlayerController() || LoginWidget)
	{
		return;
	}

	if (!LoginWidgetClass)
	{
		LoginWidgetClass = UMyBondageLifeLoginWidget::StaticClass();
	}

	LoginWidget = CreateWidget<UMyBondageLifeLoginWidget>(this, LoginWidgetClass);
	if (!LoginWidget)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("Login: could not create the login widget."));
		return;
	}

	LoginWidget->OnLoginCompleted.AddDynamic(this, &AMyBondageLifePlayerController::HandleLoginCompleted);
	LoginWidget->AddToViewport(LoginZOrder);

	// The login screen owns the keyboard.
	SetMenuInputMode(true);
}

void AMyBondageLifePlayerController::HideLogin()
{
	if (LoginWidget)
	{
		LoginWidget->OnLoginCompleted.RemoveDynamic(this, &AMyBondageLifePlayerController::HandleLoginCompleted);
		LoginWidget->RemoveFromParent();
		LoginWidget = nullptr;
	}
}

bool AMyBondageLifePlayerController::IsLoginVisible() const
{
	return LoginWidget != nullptr && LoginWidget->IsInViewport();
}

// ---------------------------------------------------------------------------
// Main menu
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::ShowMainScene()
{
	if (!IsLocalPlayerController() || MainSceneWidget)
	{
		return;
	}

	if (!MainSceneWidgetClass)
	{
		MainSceneWidgetClass = UMainSceneWidget::StaticClass();
	}

	MainSceneWidget = CreateWidget<UMainSceneWidget>(this, MainSceneWidgetClass);
	if (!MainSceneWidget)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("MainScene: could not create the menu widget."));
		return;
	}

	MainSceneWidget->AddToViewport(MenuZOrder);

	SetMenuInputMode(true);
}

void AMyBondageLifePlayerController::HideMainScene()
{
	if (MainSceneWidget)
	{
		MainSceneWidget->RemoveFromParent();
		MainSceneWidget = nullptr;
	}
}

bool AMyBondageLifePlayerController::IsMainSceneVisible() const
{
	return MainSceneWidget != nullptr && MainSceneWidget->IsInViewport();
}

// ---------------------------------------------------------------------------
// Session overlay
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::ShowHostInfo()
{
	if (!IsLocalPlayerController() || HostInfoWidget)
	{
		return;
	}

	if (!HostInfoWidgetClass)
	{
		HostInfoWidgetClass = UMyBondageLifeHostInfoWidget::StaticClass();
	}

	HostInfoWidget = CreateWidget<UMyBondageLifeHostInfoWidget>(this, HostInfoWidgetClass);
	if (HostInfoWidget)
	{
		if (MainHudWidget && MainHudWidget->WidgetTree)
		{
			if (UTextBlock* RoomText = Cast<UTextBlock>(MainHudWidget->WidgetTree->FindWidget(TEXT("W_RoomInfoHost_Text"))))
			{
				HostInfoWidget->SetExternalLabel(RoomText);
			}
		}
		if (!HostInMainHud(TEXT("W_RoomInfoHost"), HostInfoWidget))
		{
			HostInfoWidget->AddToViewport(HostInfoZOrder);
		}
	}
}

void AMyBondageLifePlayerController::HideHostInfo()
{
	if (HostInfoWidget)
	{
		HostInfoWidget->RemoveFromParent();
		HostInfoWidget = nullptr;
	}
}

// ---------------------------------------------------------------------------
// Nameplates
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::ShowNameplateLayer()
{
	if (!IsLocalPlayerController() || NameplateLayer)
	{
		return;
	}

	if (!NameplateLayerClass)
	{
		NameplateLayerClass = UMyBondageLifeNameplateLayer::StaticClass();
	}

	NameplateLayer = CreateWidget<UMyBondageLifeNameplateLayer>(this, NameplateLayerClass);
	if (NameplateLayer)
	{
		NameplateLayer->AddToViewport(NameplateZOrder);
	}
}

void AMyBondageLifePlayerController::HideNameplateLayer()
{
	if (NameplateLayer)
	{
		NameplateLayer->RemoveFromParent();
		NameplateLayer = nullptr;
	}
}

// ---------------------------------------------------------------------------
// In-game menu (Escape)
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::ToggleGameMenu()
{
	// Escape while typing cancels the chat input instead of opening the menu.
	if (bChatTextInput)
	{
		LeaveChatInputMode(true);
		return;
	}

	// 面板/弹层优先（规则、衣柜弹层、表情、消息通知）。
	if ((GameMenuWidget && GameMenuWidget->CloseRoomInfo()) || HandleEscapePanels())
	{
		return;
	}

	if (bWardrobeOpen)
	{
		ToggleWardrobe();
		return;
	}

	if (bFriendPanelOpen)
	{
		ToggleFriendList();
		return;
	}

	if (bPlayerInfoOpen)
	{
		TogglePlayerInfo();
		return;
	}

	// The Escape that just closed the chat must not also open the menu.
	if (FPlatformTime::Seconds() - LastChatInputEndSeconds < 0.2)
	{
		return;
	}

	if (IsGameMenuOpen())
	{
		HideGameMenu();
	}
	else
	{
		ShowGameMenu();
	}
}

void AMyBondageLifePlayerController::ShowGameMenu()
{
	if (!IsLocalPlayerController() || GameMenuWidget)
	{
		return;
	}

	// Only meaningful while actually in a room.
	const UGameInstance* GameInstance = GetGameInstance();
	const UMyBondageLifeSessionSubsystem* Session = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeSessionSubsystem>()
		: nullptr;
	if (!Session || !Session->IsInSession())
	{
		return;
	}

	if (!GameMenuWidgetClass)
	{
		GameMenuWidgetClass = UMyBondageLifeGameMenuWidget::StaticClass();
	}

	GameMenuWidget = CreateWidget<UMyBondageLifeGameMenuWidget>(this, GameMenuWidgetClass);
	if (!GameMenuWidget)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("GameMenu: could not create the menu widget."));
		return;
	}

	GameMenuWidget->AddToViewport(GameMenuZOrder);

	// The pawn stops responding entirely. GameAndUI mode is used instead of UIOnly
	// so Escape still reaches this controller and can close the menu again.
	SetGameplayInputBlocked(true);

	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	SetInputMode(InputMode);
	bShowMouseCursor = true;
}

void AMyBondageLifePlayerController::HideGameMenu()
{
	if (GameMenuWidget)
	{
		GameMenuWidget->RemoveFromParent();
		GameMenuWidget = nullptr;
	}

	SetGameplayInputBlocked(false);
	RefreshChatInputState();
}

bool AMyBondageLifePlayerController::IsGameMenuOpen() const
{
	return GameMenuWidget != nullptr && GameMenuWidget->IsInViewport();
}

void AMyBondageLifePlayerController::SetGameplayInputBlocked(bool bBlocked)
{
	if (bGameplayInputBlocked == bBlocked)
	{
		return;
	}

	bGameplayInputBlocked = bBlocked;

	if (bBlocked)
	{
		SetIgnoreMoveInput(true);
		SetIgnoreLookInput(true);
	}
	else
	{
		// SetIgnore*Input are counters, so repeated blocking would leave them above
		// zero and the pawn would never respond again. Resetting clears them.
		ResetIgnoreMoveInput();
		ResetIgnoreLookInput();   // look was blocked above as well; must be cleared too
	}

	if (APawn* ControlledPawn = GetPawn())
	{
		if (bBlocked)
		{
			ControlledPawn->DisableInput(this);
		}
		else
		{
			ControlledPawn->EnableInput(this);
		}
	}
}

void AMyBondageLifePlayerController::SetMenuInputMode(bool bMenuMode)
{
	if (bMenuMode)
	{
		FInputModeUIOnly InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(InputMode);
		bShowMouseCursor = true;
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
	}
}

// ---------------------------------------------------------------------------
// Chat
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::ShowChat()
{
	if (!IsLocalPlayerController() || ChatWidget)
	{
		return;
	}

	if (!ChatWidgetClass)
	{
		ChatWidgetClass = UMyBondageLifeChatWidget::StaticClass();
	}

	ChatWidget = CreateWidget<UMyBondageLifeChatWidget>(this, ChatWidgetClass);
	if (!ChatWidget)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("Chat: could not create the chat widget."));
		return;
	}

	ChatWidget->OnMessageSubmitted.AddDynamic(this, &AMyBondageLifePlayerController::HandleChatMessageSubmitted);

	ChatWidget->OnInputEnded.AddDynamic(this, &AMyBondageLifePlayerController::HandleChatInputEnded);
	if (!HostInMainHud(TEXT("W_ChatHost"), ChatWidget))
		{
			ChatWidget->AddToViewport(ChatZOrder);
		}

	// Join/leave notices that arrived while the level was still loading.
	for (const FString& PendingMessage : PendingSystemMessages)
	{
		ChatWidget->AddSystemMessage(PendingMessage);
	}
	PendingSystemMessages.Reset();

	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->OnSystemChatMessage.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleSystemChatMessage);
		for (const FString& Message : Account->TakePendingPersonalSystemMessages())
		{
			ChatWidget->AddSystemMessage(Message);
		}
	}
}

void AMyBondageLifePlayerController::HideChat()
{
	if (bChatTextInput)
	{
		LeaveChatInputMode(true);
	}

	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->OnSystemChatMessage.RemoveDynamic(this, &AMyBondageLifePlayerController::HandleSystemChatMessage);
	}
	if (ChatWidget)
	{
		ChatWidget->RemoveFromParent();
		ChatWidget = nullptr;
	}
}

void AMyBondageLifePlayerController::EnterChatInputMode()
{
	if (!ChatWidget)
	{
		return;
	}

	bChatTextInput = true;
	RefreshChatInputState();
	ChatWidget->BeginTextInput();
}

void AMyBondageLifePlayerController::LeaveChatInputMode(bool bClearText)
{
	if (ChatWidget)
	{
		// EndTextInput broadcasts OnInputEnded, which runs HandleChatInputEnded.
		ChatWidget->EndTextInput(bClearText);
	}

	if (bChatTextInput)
	{
		bChatTextInput = false;
		RefreshChatInputState();
	}

	LastChatInputEndSeconds = FPlatformTime::Seconds();
}

void AMyBondageLifePlayerController::HandleChatEnterPressed()
{
	if (bChatTextInput || bAltMouseMode || IsGameMenuOpen())
	{
		return;
	}

	EnterChatInputMode();
}

void AMyBondageLifePlayerController::HandleAltPressed()
{
	if (IsGameMenuOpen() || bChatTextInput || bAltMouseMode || bPlayerInfoOpen || bFriendPanelOpen)
	{
		return;
	}

	bAltMouseMode = true;
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::HandleAltReleased()
{
	if (!bAltMouseMode)
	{
		return;
	}

	bAltMouseMode = false;
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::HandleChatMessageSubmitted(const FString& Message)
{
	// 同一条内容在极短时间内重复提交：直接忽略（Enter 与 OnTextCommitted 会各来一次）。
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (Message == LastSubmittedChatText && (Now - LastSubmittedChatTime) < 0.8)
	{
		UE_LOG(LogMyBondageLife, Log, TEXT("Chat: duplicate submit ignored"));
		return;
	}
	LastSubmittedChatText = Message;
	LastSubmittedChatTime = Now;

	// "/" 开头的输入是指令（如 /safeword），不当作聊天内容发送。
	const FString Trimmed = Message.TrimStartAndEnd();
	if (Trimmed.StartsWith(TEXT("/")))
	{
		ExecuteChatCommand(Trimmed);
		return;
	}

	// CantOOC：含 * / : 的发言直接拦下，并广播系统提示。
	if (UMyBondageLifeAccountSubsystem* RuleAccount = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		if (RuleAccount->IsRuleEnabled(TEXT("CantOOC")) && IsOOCMessage(Trimmed))
		{
			if (AMyBondageLifeCharacter* OOCCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
			{
				// 复用表情广播接口（text 覆盖），所有人可见且不受口球影响。
				const FString OOCNotice = FString::Printf(TEXT("%s\u8BD5\u56FE\u8FDB\u884Cooc\u804A\u5929\u88AB\u7981\u6B62"), *OOCCharacter->GetCharacterName().ToString());
				RuleAccount->BroadcastSystemText(OOCNotice, TEXT("CantOOC"));
				UE_LOG(LogMyBondageLife, Log, TEXT("OOC: blocked chat, broadcast via text override"));
			}
			return;
		}
	}

	// 语吃（性欲 ≥ 40）：先叠词/尾巴，再由服务端做堵嘴混淆。
	const FString Stuttered = ApplyLibidoStutter(Message, SexValue);
	if (Stuttered != Message)
	{
		UE_LOG(LogMyBondageLife, Log, TEXT("Chat: stutter '%s' -> '%s' (libido=%.0f)"), *Message, *Stuttered, SexValue);
	}

	// Whitelist_Hear：嘴被堵住时把原句和许可 UID 一起带给服务器，由收件人决定是否显示原文。
	FString Payload = Stuttered;
	if (const AMyBondageLifeCharacter* ListenCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		if (ListenCharacter->GetGagActive())
		{
			if (const UMyBondageLifeAccountSubsystem* RuleAccount = GetGameInstance()
				? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
			{
				FMyBondageLifeRuleDetail HearDetail;
				if (RuleAccount->IsRuleEnabled(TEXT("Whitelist_Hear"))
					&& RuleAccount->GetRuleDetailStruct(TEXT("Whitelist_Hear"), HearDetail)
					&& HearDetail.Ints.Num() > 0)
				{
					FString UidList = FString::JoinBy(HearDetail.Ints, TEXT(","), [](int32 Value) { return FString::FromInt(Value); });
					Payload = FString::Printf(TEXT("<WH|%s|%s>"), *UidList, *Stuttered);

				UE_LOG(LogMyBondageLife, Log, TEXT("Whitelist_Hear: sending uids [%s] enabled=%d"), *UidList, RuleAccount->IsRuleEnabled(TEXT("Whitelist_Hear")) ? 1 : 0);
				}
			}
	}
	}

	ServerSendChatMessage(Payload);

	// 任务：戴口球说话（每次发言上报一次，服务端批量推进同类任务）。
	if (const AMyBondageLifeCharacter* SpeakCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		if (SpeakCharacter->GetGagActive())
		{
			if (UMyBondageLifeAccountSubsystem* QuestAccount = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
			{
				QuestAccount->ReportQuestProgress(TEXT("GagAndSpeak"));
			}
		}
	}
}

void AMyBondageLifePlayerController::ExecuteChatCommand(const FString& CommandLine)
{
	FString Command = CommandLine;
	Command.RemoveFromStart(TEXT("/"));

	FString Name = Command;
	FString Args;
	if (!Command.Split(TEXT(" "), &Name, &Args))
	{
		Name = Command;
		Args.Reset();
	}
	Name = Name.ToLower();

	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	if (Name == TEXT("safeword"))
	{

		Account->RequestSafeword();
		return;
	}

	if (Name == TEXT("removeallrestraint"))
	{
		AMyBondageLifeCharacter* RemoveChar = Cast<AMyBondageLifeCharacter>(GetPawn());
		if (!RemoveChar)
		{
			return;
		}

		int32 RemovedCount = 0;
		const TArray<int32> WornSlots = RemoveChar->GetWornRestraintSlots();
		for (int32 Slot : WornSlots)
		{
			// 跳过带锁的拘束。
			if (Account->HasRestraintLock(Slot))
			{
				continue;
			}
			if (RemoveChar->GetRestraintItemIdForSlot(Slot).IsNone())
			{
				continue;
			}
			Account->UnequipRestraint(Slot);
			++RemovedCount;
		}
		ShowSystemChatMessage(FString::Printf(TEXT("已解除 %d 件未上锁的拘束"), RemovedCount));
		return;
	}


	ShowSystemChatMessage(FString::Printf(TEXT("未知指令：/%s"), *Name));
}

void AMyBondageLifePlayerController::HandleChatInputEnded()
{
	// The widget already left text mode (submitted or cancelled).
	bChatTextInput = false;
	LastChatInputEndSeconds = FPlatformTime::Seconds();
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::ServerSendChatMessage_Implementation(const FString& Message)
{
	const FString TrimmedMessage = Message.TrimStartAndEnd();
	if (TrimmedMessage.IsEmpty())
	{
		return;
	}

	// Character name only, matching the nameplate.
	FString RoleName;
	AMyBondageLifeCharacter* SenderCharacter = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (SenderCharacter)
	{
		RoleName = SenderCharacter->GetCharacterName().ToString();
	}
	if (RoleName.IsEmpty())
	{
		RoleName = TEXT("\u89D2\u8272\u540D");
	}

	const FString SenderName = RoleName;

	// 解析 Whitelist_Hear 标记：<WH|uid,uid|原文>
	FString PlainMessage = TrimmedMessage;
	FString WhitelistUids;
	FString WhitelistOriginal;
	if (TrimmedMessage.StartsWith(TEXT("<WH|")))
	{
		FString Rest = TrimmedMessage.RightChop(4);
		int32 SeparatorIndex = INDEX_NONE;
		if (Rest.FindChar(TCHAR('|'), SeparatorIndex))
		{
			WhitelistUids = Rest.Left(SeparatorIndex);
			WhitelistOriginal = Rest.RightChop(SeparatorIndex + 1);
			WhitelistOriginal.RemoveFromEnd(TEXT(">"));
			PlainMessage = WhitelistOriginal;
		}
	}

	// 嘴里塞着东西时，正文换成堵嘴后的发音再广播。
	// 放在服务端做：所有客户端（包括自己）看到的是同一份文本，客户端也绕不过去。
	FString OutgoingMessage = PlainMessage;
	if (SenderCharacter && SenderCharacter->GetGagActive())
	{
		const FName GagProfile = SenderCharacter->GetGagProfileId();
		if (!GagProfile.IsNone())
		{
			FMyBondageLifeGarblerOptions GarblerOptions;
			const FString Garbled = FMyBondageLifeGarbler::Garble(PlainMessage, { GagProfile }, GarblerOptions);
			// 密封头套XL 这类"完全发不出声"的档位会得到空串：补一个省略号占位，
			// 绝不能退回原文（否则等于没堵嘴）。
			OutgoingMessage = Garbled.IsEmpty() ? FString(TEXT("\u2026\u2026")) : Garbled;
			UE_LOG(LogMyBondageLife, Log, TEXT("Chat: gagged [%s] %s -> %s"),
				*GagProfile.ToString(), *TrimmedMessage, *OutgoingMessage);
		}
	}

	{
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (SenderCharacter && !PlainMessage.IsEmpty())
	{
		SenderCharacter->TryPlayGaggedChatSound();
	}

	{
	}

	// 白名单收件人需要原句：附在正文后面（不参与混淆）。
	if (!WhitelistUids.IsEmpty())
	{
		OutgoingMessage = FString::Printf(TEXT("%s<WH|%s|%s>"), *OutgoingMessage, *WhitelistUids, *WhitelistOriginal);
	}

	// Deliver to everyone in the room, including the sender.
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (AMyBondageLifePlayerController* OtherController = Cast<AMyBondageLifePlayerController>(It->Get()))
		{
			const APlayerState* SenderState = GetPlayerState<APlayerState>();
			const FString SenderAccount = SenderState ? SenderState->GetPlayerName() : FString();
			OtherController->ClientReceiveChatMessage(SenderAccount, SenderName, OutgoingMessage);
		}
	}
}

void AMyBondageLifePlayerController::ClientReceiveChatMessage_Implementation(const FString& SenderAccount, const FString& SenderName, const FString& Message)
{
	// Whitelist_Hear：<WH|uid,uid|原文> 标记；命中白名单的收件人显示「混淆（原文）」。
	FString DisplayMessage = Message;
	{
		int32 MarkerIndex = INDEX_NONE;
		if (DisplayMessage.FindChar(TCHAR('<'), MarkerIndex))
		{
			const FString Tail = DisplayMessage.Mid(MarkerIndex);
			if (Tail.StartsWith(TEXT("<WH|")))
			{
				const FString Body = Tail.RightChop(4);
				int32 SeparatorIndex = INDEX_NONE;
				if (Body.FindChar(TCHAR('|'), SeparatorIndex))
				{
					const FString UidList = Body.Left(SeparatorIndex);
					FString Original = Body.RightChop(SeparatorIndex + 1);
					Original.RemoveFromEnd(TEXT(">"));

					const FString Garbled = DisplayMessage.Left(MarkerIndex);
					DisplayMessage = Garbled;

					if (const UMyBondageLifeAccountSubsystem* ChatAccount = GetGameInstance()
						? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
					{
				const FString OwnUid = ChatAccount->GetOwnUid();
				const bool bSenderIsSelf = !SenderAccount.IsEmpty()
					&& SenderAccount.Equals(ChatAccount->GetAccountName(), ESearchCase::IgnoreCase);

				// 只有白名单命中才显示原文（发送者也不例外，除非把自己填进白名单）。
				TArray<FString> AllowedUids;
				UidList.ParseIntoArray(AllowedUids, TEXT(","), true);
				const bool bWhitelisted = !OwnUid.IsEmpty() && AllowedUids.ContainsByPredicate(
					[&OwnUid](const FString& Entry)
					{
						const FString Trimmed = Entry.TrimStartAndEnd();
						return !Trimmed.IsEmpty() && Trimmed != TEXT("0") && Trimmed == OwnUid;
					});

				UE_LOG(LogMyBondageLife, Log, TEXT("Whitelist_Hear: receive uids=[%s] own=%s sender=%s isSelf=%d hit=%d"),
					*UidList, *OwnUid, *SenderAccount, bSenderIsSelf ? 1 : 0, bWhitelisted ? 1 : 0);

				if (bWhitelisted)
						{
							DisplayMessage = FString::Printf(TEXT("%s\uFF08%s\uFF09"), *Garbled, *Original);
						}
					}
				}
			}
		}
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Chat: [%s] %s"), *SenderName, *Message);

	// 耳罩：把收到的聊天（含自己）按听觉混淆档位处理后显示。
	if (const AMyBondageLifeCharacter* OwnCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		const FName HearingProfile = OwnCharacter->GetHearingGagProfileId();
		if (!HearingProfile.IsNone())
		{
			FMyBondageLifeGarblerOptions HearingOptions;
			DisplayMessage = FMyBondageLifeGarbler::Garble(DisplayMessage, { HearingProfile }, HearingOptions);
		}
	}

	{
		// Contract partners are labelled: [奴隶] (purple) for my slaves, [主人] (red)
		// for my master; third parties never see the prefix.
		FString Prefix;
		FLinearColor PrefixColor(1.0f, 1.0f, 1.0f);

		if (UGameInstance* GameInstance = GetGameInstance())
		{
			if (const UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
			{
				const EMyBondageLifeContractRole ContractRole = Account->GetContractRoleWith(SenderAccount);
				if (ContractRole == EMyBondageLifeContractRole::TemporaryMaster || ContractRole == EMyBondageLifeContractRole::Master)
				{
					Prefix = TEXT("[\u5974\u96B6]");
					PrefixColor = FLinearColor(0.72f, 0.42f, 1.0f);
				}
				else if (ContractRole == EMyBondageLifeContractRole::TemporarySlave || ContractRole == EMyBondageLifeContractRole::Slave)
				{
					Prefix = TEXT("[\u4E3B\u4EBA]");
					PrefixColor = FLinearColor(1.0f, 0.28f, 0.28f);
				}
			}
		}

		UMyBondageLifeChatWidget* CurrentChat = ChatWidget.Get();
		if (!IsValid(CurrentChat) || IsActorBeingDestroyed())
		{
			return;
		}
		if (Prefix.IsEmpty())
		{
			CurrentChat->AddChatMessage(SenderName, DisplayMessage);
		}
		else
		{
			CurrentChat->AddChatMessageWithPrefix(Prefix, PrefixColor, SenderName, DisplayMessage);
		}
	}
}

void AMyBondageLifePlayerController::ClientReceiveSystemMessage_Implementation(const FString& Message)
{
	if (ChatWidget)
	{
		ChatWidget->AddSystemMessage(Message);
		return;
	}

	// The chat widget is created when the player enters the game; keep early
	// notices so a freshly joined client still sees them.
	PendingSystemMessages.Add(Message);
}

void AMyBondageLifePlayerController::BroadcastSystemMessage(const FString& Message)
{
	{
	}

	UWorld* World = GetWorld();
	if (!World || !HasAuthority())
	{
		return;
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Chat: %s"), *Message);

	// Everyone in the room sees it, the host included.
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (AMyBondageLifePlayerController* OtherController = Cast<AMyBondageLifePlayerController>(It->Get()))
		{
			OtherController->ClientReceiveSystemMessage(Message);
		}
	}
}

void AMyBondageLifePlayerController::ServerAnnounceControlChange_Implementation(
	const FString& TargetAccount, EMyBondageLifeControlNotice Notice, int32 Level)
{
	const AMyBondageLifeCharacter* Operator = Cast<AMyBondageLifeCharacter>(GetPawn());
	UWorld* World = GetWorld();
	if (!Operator || !World || TargetAccount.IsEmpty())
	{
		return;
	}

	for (TActorIterator<AMyBondageLifeCharacter> It(World); It; ++It)
	{
		const AMyBondageLifeCharacter* Target = *It;
		if (!IsValid(Target) || Target == Operator || !Target->GetPlayerState()
			|| !Target->GetAccountName().Equals(TargetAccount, ESearchCase::IgnoreCase))
		{
			continue;
		}

		const FString OperatorName = GetDisplayCharacterName();
		const FString CharacterName = Target->GetCharacterName().ToString();
		const FString& TargetName = CharacterName.IsEmpty() ? TargetAccount : CharacterName;
		switch (Notice)
		{
		case EMyBondageLifeControlNotice::Kneel:
			BroadcastSystemMessage(FString::Printf(TEXT("%s命令%s强制跪了下来"), *OperatorName, *TargetName));
			break;
		case EMyBondageLifeControlNotice::Release:
			BroadcastSystemMessage(FString::Printf(TEXT("%s允许%s可以继续自由行动"), *OperatorName, *TargetName));
			break;
		case EMyBondageLifeControlNotice::Orgasm:
			if (Level >= 0 && Level <= 4)
			{
				BroadcastSystemMessage(FString::Printf(TEXT("%s控制了%s的高潮进度为%s"),
					*OperatorName, *TargetName, UMyBondageLifeAccountSubsystem::GetOrgasmControlLabel(Level)));
			}
			break;
		}
		return;
	}
}

FString AMyBondageLifePlayerController::GetDisplayCharacterName() const
{
	if (const AMyBondageLifeCharacter* PlayerCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		const FString RoleName = PlayerCharacter->GetCharacterName().ToString();
		if (!RoleName.IsEmpty())
		{
			return RoleName;
		}
	}

	if (const APlayerState* OwningPlayerState = PlayerState)
	{
		const FString AccountName = OwningPlayerState->GetPlayerName();
		if (!AccountName.IsEmpty())
		{
			return AccountName;
		}
	}

	// "玩家"
	return TEXT("\u73A9\u5BB6");
}

void AMyBondageLifePlayerController::RefreshChatInputState()
{
	// While the Escape menu is up it owns the input mode.
	if (IsGameMenuOpen())
	{
		return;
	}

	const bool bBlocked = bChatTextInput || bAltMouseMode || bPlayerInfoOpen || bFriendPanelOpen
		|| bFriendRequestPending || bWardrobeOpen || bSocialModalOpen || bMessageCenterOpen
		|| bEmotePanelOpen || bRemotePanelOpen || bRulePanelOpen || bRuleDetailOpen || bShopOpen || bQuestOpen;

	SetGameplayInputBlocked(bBlocked);

	if (bBlocked)
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		SetInputMode(InputMode);

		// Alt and the panels free the mouse; typing keeps the cursor hidden.
		bShowMouseCursor = bAltMouseMode || bPlayerInfoOpen || bFriendPanelOpen
			|| bFriendRequestPending || bWardrobeOpen || bSocialModalOpen || bMessageCenterOpen
			|| bEmotePanelOpen || bRemotePanelOpen || bRulePanelOpen || bRuleDetailOpen || bShopOpen || bQuestOpen;
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
	}
}

// ---------------------------------------------------------------------------
// Player info
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::ShowPlayerInfo()
{
	if (!IsLocalPlayerController() || PlayerInfoWidget)
	{
		return;
	}

	if (!PlayerInfoWidgetClass)
	{
		UClass* DesignedInfo = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_PlayerInfo.WBP_PlayerInfo_C"));
		PlayerInfoWidgetClass = DesignedInfo ? DesignedInfo : UMyBondageLifePlayerInfoWidget::StaticClass();
	}

	PlayerInfoWidget = CreateWidget<UMyBondageLifePlayerInfoWidget>(this, PlayerInfoWidgetClass);
	if (!PlayerInfoWidget)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("PlayerInfo: could not create the widget."));
		return;
	}

	PlayerInfoWidget->OnPanelOpenChanged.AddDynamic(this, &AMyBondageLifePlayerController::HandlePlayerInfoOpenChanged);
	PlayerInfoWidget->OnAddFriendRequested.AddDynamic(this, &AMyBondageLifePlayerController::HandleAddFriendRequested);
	PlayerInfoWidget->OnContractRequested.AddDynamic(this, &AMyBondageLifePlayerController::HandleContractRequested);

	// A new body height or hairstyle has to reach this pawn (and replicate to everyone else).
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->OnHeightChanged.AddDynamic(this, &AMyBondageLifePlayerController::HandleHeightChanged);
			Account->OnHairChanged.AddDynamic(this, &AMyBondageLifePlayerController::HandleHairChanged);
		}
	}
	PlayerInfoWidget->AddToViewport(PlayerInfoZOrder);
}

void AMyBondageLifePlayerController::HidePlayerInfo()
{
	// Closing the panel keeps the bottom entry (and its C binding) available.
	if (PlayerInfoWidget)
	{
		PlayerInfoWidget->SetPanelOpen(false);
	}

	bPlayerInfoOpen = false;
}

bool AMyBondageLifePlayerController::IsPlayerInfoOpen() const
{
	return bPlayerInfoOpen;
}

void AMyBondageLifePlayerController::TogglePlayerInfo()
{
	if (bTractionFollower || bKneelApplied) { return; }
	if (bClimaxLocked)
	{
		return;
	}

	if (!PlayerInfoWidget)
	{
		return;
	}

	PlayerInfoWidget->TogglePanel();
}

void AMyBondageLifePlayerController::HandlePlayerInfoOpenChanged(bool bIsOpen)
{
	bPlayerInfoOpen = bIsOpen;

	// A single place decides the input mode: opening the panel freezes the
	// character and frees the cursor, closing it hands control back to the game.
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::PlayUIShortcutClick()
{
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAudioSubsystem* Audio = GameInstance->GetSubsystem<UMyBondageLifeAudioSubsystem>())
		{
			Audio->PlayUIButtonClick();
		}
	}
}

void AMyBondageLifePlayerController::HandlePlayerInfoKeyPressed()
{
	if (bInFurniture) { return; }
	if (bTractionFollower || bKneelApplied) { return; }
	// "C" belongs to the chat text while typing.
	if (bChatTextInput || IsGameMenuOpen())
	{
		return;
	}

	if (!PlayerInfoWidget)
	{
		return;
	}

	PlayUIShortcutClick();

	AMyBondageLifeCharacter* OwnCharacter = Cast<AMyBondageLifeCharacter>(GetPawn());

	// "C" always means *my* info: when somebody else's panel is on screen it
	// switches to the local character instead of just closing, and it only closes
	// when the local character is already the one displayed.
	if (PlayerInfoWidget->IsPanelOpen() && PlayerInfoWidget->IsDisplayingCharacter(OwnCharacter))
	{
		PlayerInfoWidget->SetPanelOpen(false);
		return;
	}

	PlayerInfoWidget->ShowCharacterInfo(OwnCharacter);
	PlayerInfoWidget->SetPanelOpen(true);
}

void AMyBondageLifePlayerController::HandleInspectPressed()
{
	if (bInFurniture) { return; }

	if (bTractionFollower || bKneelApplied) { return; }
	if (!PlayerInfoWidget)
	{
		return;
	}

	// Any open panel owns the input: F must not stack another window on top.
	if (PlayerInfoWidget->IsPanelOpen()
		|| IsWardrobeOpen()
		|| (FriendListWidget && FriendListWidget->IsPanelOpen()))
	{
		return;
	}
	const AMyBondageLifeCharacter* Target = NearbyCharacter.Get();

	// Same rule as "C": switch the subject first, close only when it is already
	// the character on screen.
	if (Target && !(PlayerInfoWidget->IsPanelOpen() && PlayerInfoWidget->IsDisplayingCharacter(Target)))
	{
		PlayerInfoWidget->ShowCharacterInfo(Target);
		PlayerInfoWidget->SetPanelOpen(true);
		return;
	}

	if (bPlayerInfoOpen)
	{
		PlayerInfoWidget->SetPanelOpen(false);
	}
}

void AMyBondageLifePlayerController::HandleHandItemLeftPressed()
{
	ExecuteHandItemInteraction(1);
}

void AMyBondageLifePlayerController::HandleHandItemRightPressed()
{
	ExecuteHandItemInteraction(2);
}

void AMyBondageLifePlayerController::ExecuteHandItemInteraction(int32 InteractionType)
{
	if (!IsLocalPlayerController() || bGameplayInputBlocked || bChatTextInput || IsGameMenuOpen() || bAltMouseMode)
	{
		return;
	}

	AMyBondageLifeCharacter* OwnCharacter = Cast<AMyBondageLifeCharacter>(GetPawn());
	AMyBondageLifeCharacter* Target = HandItemTarget.Get();
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	UWorld* World = GetWorld();
	if (!OwnCharacter || !Target || Target == OwnCharacter || !Account || !World)
	{
		return;
	}

	const FString ItemId = Account->GetHandItem();
	const FMyBondageLifeHandItem* Item = ItemId.IsEmpty() ? nullptr : FMyBondageLifeHandItemCatalog::Find(FName(*ItemId));
	if (!Item)
	{
		return;
	}
	if ((InteractionType == 1 && !Item->bHasLMBAction)
		|| (InteractionType == 2 && !Item->bHasRMBAction)
		|| (InteractionType != 1 && InteractionType != 2))
	{
		return;
	}
	if (OwnCharacter->IsArmsRestrained() || OwnCharacter->GetLegActive())
	{
		return;
	}
	if (Item->InteractionDistance <= 0.0f
		|| FVector::Dist(OwnCharacter->GetActorLocation(), Target->GetActorLocation()) > Item->InteractionDistance)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	if (Now < HandItemCooldownEndTime)
	{
		return;
	}

	// Face the target immediately on the owning client; the server repeats the
	// authoritative rotation in the multicast.
	FVector Delta = Target->GetActorLocation() - OwnCharacter->GetActorLocation();
	Delta.Z = 0.0f;
	if (!Delta.IsNearlyZero())
	{
		OwnCharacter->SetActorRotation(FRotator(0.0f, Delta.Rotation().Yaw, 0.0f));
	}

	HandItemCooldownEndTime = Now + 3.0;
	OwnCharacter->ServerPlayHandItemAction(Target, InteractionType);
}

void AMyBondageLifePlayerController::UpdateHandItemInteraction()
{
	auto HideHandItemHud = [this]()
	{
		HandItemTarget.Reset();
		RemoveHandItemTargetMarker();
		if (HandItemHudWidget)
		{
			HandItemHudWidget->HidePrompt();
		}
	};

	if (!IsLocalPlayerController() || bGameplayInputBlocked || bChatTextInput || IsGameMenuOpen() || bAltMouseMode)
	{
		HideHandItemHud();
		return;
	}

	AMyBondageLifeCharacter* OwnCharacter = Cast<AMyBondageLifeCharacter>(GetPawn());
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	UWorld* World = GetWorld();
	if (!OwnCharacter || !Account || !World)
	{
		HideHandItemHud();
		return;
	}

	const FString ItemId = Account->GetHandItem();
	const FMyBondageLifeHandItem* Item = ItemId.IsEmpty() ? nullptr : FMyBondageLifeHandItemCatalog::Find(FName(*ItemId));
	if (!Item || !Item->HasAnyAction() || Item->InteractionDistance <= 0.0f
		|| OwnCharacter->IsArmsRestrained() || OwnCharacter->GetLegActive())
	{
		HideHandItemHud();
		return;
	}

	FVector CameraLocation;
	FRotator CameraRotation;
	GetPlayerViewPoint(CameraLocation, CameraRotation);

	FHitResult Hit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(HandItemAim), true);
	QueryParams.AddIgnoredActor(OwnCharacter);
	AMyBondageLifeCharacter* Target = nullptr;
	if (World->LineTraceSingleByChannel(Hit, CameraLocation,
		CameraLocation + CameraRotation.Vector() * 10000.0f, ECC_Pawn, QueryParams))
	{
		Target = Cast<AMyBondageLifeCharacter>(Hit.GetActor());
	}
	if (!Target || Target == OwnCharacter
		|| FVector::Dist(OwnCharacter->GetActorLocation(), Target->GetActorLocation()) > Item->InteractionDistance)
	{
		HideHandItemHud();
		return;
	}

	HandItemTarget = Target;
	// A local-only screen-space widget X on the selected target. It is never
	// replicated, so only this client sees it.
	if (!IsValid(HandItemTargetMarker) || HandItemTargetMarker->GetOwner() != Target)
	{
		RemoveHandItemTargetMarker();
		HandItemTargetMarker = NewObject<UWidgetComponent>(Target);
		if (HandItemTargetMarker)
		{
			HandItemTargetMarker->SetWidgetClass(UMyBondageLifeHandItemTargetMarkerWidget::StaticClass());
			HandItemTargetMarker->SetWidgetSpace(EWidgetSpace::Screen);
			HandItemTargetMarker->SetDrawSize(FVector2D(44.0f, 44.0f));
			HandItemTargetMarker->SetPivot(FVector2D(0.5f, 0.5f));
			HandItemTargetMarker->SetTwoSided(true);
			HandItemTargetMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			HandItemTargetMarker->SetGenerateOverlapEvents(false);
			HandItemTargetMarker->SetupAttachment(Target->GetRootComponent());
			HandItemTargetMarker->RegisterComponent();
			HandItemTargetMarker->SetRelativeLocation(FVector(0.0f, 0.0f, 30.0f));
		}
	}
	if (!HandItemHudWidget)
	{
		HandItemHudWidget = CreateWidget<UMyBondageLifeHandItemHudWidget>(this, UMyBondageLifeHandItemHudWidget::StaticClass());
		if (HandItemHudWidget)
		{
			HandItemHudWidget->AddToViewport(55);
		}
	}

	auto ResolveName = [](const AMyBondageLifeCharacter* InCharacter, const FString& Fallback) -> FString
	{
		if (InCharacter)
		{
			FString Name = InCharacter->GetCharacterName().ToString();
			if (Name.IsEmpty())
			{
				Name = InCharacter->GetAccountName();
			}
			if (!Name.IsEmpty())
			{
				return Name;
			}
		}
		return Fallback;
	};
	const FString OwnName = ResolveName(OwnCharacter, Account->GetAccountName());
	const FString TargetName = ResolveName(Target, Target->GetName());

	const double Remaining = HandItemCooldownEndTime - World->GetTimeSeconds();
	FString PromptText;
	if (Remaining > 0.0)
	{
		PromptText = FString::Printf(TEXT("\u4E92\u52A8\u51B7\u5374\u4E2D: %.1f\u79D2"), Remaining);
	}
	else
	{
		auto FormatTip = [&OwnName, &TargetName](const FString& Tip) -> FString
		{
			FString Result = Tip;
			Result = Result.Replace(TEXT("{me}"), *OwnName, ESearchCase::CaseSensitive);
			Result = Result.Replace(TEXT("{target}"), *TargetName, ESearchCase::CaseSensitive);
			return Result;
		};
		if (Item->bHasLMBAction)
		{
			PromptText = FString::Printf(TEXT("[\u5DE6\u952E] %s"), *FormatTip(Item->LMBTipText));
		}
		if (Item->bHasRMBAction)
		{
			if (!PromptText.IsEmpty())
			{
				PromptText += TEXT("\n");
			}
			PromptText += FString::Printf(TEXT("[\u53F3\u952E] %s"), *FormatTip(Item->RMBTipText));
		}
	}

	if (HandItemHudWidget)
	{
		HandItemHudWidget->SetPrompt(PromptText);
	}
}

void AMyBondageLifePlayerController::RemoveHandItemTargetMarker()
{
	if (IsValid(HandItemTargetMarker))
	{
		HandItemTargetMarker->DestroyComponent();
	}
	HandItemTargetMarker = nullptr;
}

void AMyBondageLifePlayerController::UpdateNearbyCharacter()
{
	NearbyCharacter = nullptr;

	if (!PlayerInfoWidget || bPlayerInfoOpen || bChatTextInput || IsGameMenuOpen())
	{
		if (PlayerInfoWidget)
		{
			PlayerInfoWidget->SetInteractionHintTarget(nullptr);
		}
		return;
	}

	const APawn* OwnPawn = GetPawn();
	{
	}

	UWorld* World = GetWorld();
	if (!OwnPawn || !World)
	{
		PlayerInfoWidget->SetInteractionHintTarget(nullptr);
		return;
	}

	// Nearest other player inside the interaction range.
	AMyBondageLifeCharacter* Nearest = nullptr;
	float NearestDistanceSq = FMath::Square(InteractionRange);

	for (TActorIterator<AMyBondageLifeCharacter> It(World); It; ++It)
	{
		AMyBondageLifeCharacter* Other = *It;
		if (!Other || Other == OwnPawn)
		{
			continue;
		}

		const float DistanceSq = FVector::DistSquared(OwnPawn->GetActorLocation(), Other->GetActorLocation());
		if (DistanceSq <= NearestDistanceSq)
		{
			NearestDistanceSq = DistanceSq;
			Nearest = Other;
		}
	}

	NearbyCharacter = Nearest;

	// Nearest wins when several players are in range.
	PlayerInfoWidget->SetInteractionHintTarget(Nearest);
}

// ---------------------------------------------------------------------------
// Friends
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::ShowFriendList()
{
	if (!IsLocalPlayerController() || FriendListWidget)
	{
		return;
	}

	if (!FriendListWidgetClass)
	{
		UClass* DesignedList = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_FriendList.WBP_FriendList_C"));
		FriendListWidgetClass = DesignedList ? DesignedList : UMyBondageLifeFriendListWidget::StaticClass();
	}

	FriendListWidget = CreateWidget<UMyBondageLifeFriendListWidget>(this, FriendListWidgetClass);
	if (!FriendListWidget)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("Friends: could not create the widget."));
		return;
	}

	FriendListWidget->OnPanelOpenChanged.AddDynamic(this, &AMyBondageLifePlayerController::HandleFriendPanelOpenChanged);
	FriendListWidget->OnRequestAnswered.AddDynamic(this, &AMyBondageLifePlayerController::HandleFriendRequestAnswered);
	FriendListWidget->OnContractRequestAnswered.AddDynamic(this, &AMyBondageLifePlayerController::HandleContractRequestAnswered);
	FriendListWidget->OnModalChanged.AddDynamic(this, &AMyBondageLifePlayerController::HandleSocialModalChanged);

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->OnFriendRequestReceived.AddDynamic(this, &AMyBondageLifePlayerController::HandleFriendRequestReceived);
			Account->OnFriendRequestAnswered.AddDynamic(this, &AMyBondageLifePlayerController::HandleFriendAnswerFinished);
			Account->OnFriendRequestSent.AddDynamic(this, &AMyBondageLifePlayerController::HandleFriendRequestSent);
			Account->OnContractRequestReceived.AddDynamic(this, &AMyBondageLifePlayerController::HandleContractRequestReceived);
			Account->OnContractActionFinished.AddDynamic(this, &AMyBondageLifePlayerController::HandleContractActionFinished);
			Account->OnContractsChanged.AddDynamic(this, &AMyBondageLifePlayerController::HandleContractsChanged);
		}
	}
	FriendListWidget->AddToViewport(FriendListZOrder);
}

void AMyBondageLifePlayerController::HideFriendList()
{
	if (FriendListWidget)
	{
		FriendListWidget->RemoveFromParent();
		FriendListWidget = nullptr;
	}

	bFriendPanelOpen = false;
}

void AMyBondageLifePlayerController::ToggleFriendList()
{
	if (bInFurniture) { return; }
	if (bTractionFollower || bKneelApplied) { return; }
	if (bClimaxLocked)
	{
		return;
	}

	if (!FriendListWidget)
	{
		return;
	}

	FriendListWidget->TogglePanel();
}

void AMyBondageLifePlayerController::HandleFriendListKeyPressed()
{
	// "V" belongs to the chat text while typing.
	if (bChatTextInput || IsGameMenuOpen())
	{
		return;
	}

	const bool bWasOpen = bFriendPanelOpen;
	ToggleFriendList();
	if (bFriendPanelOpen != bWasOpen)
	{
		PlayUIShortcutClick();
	}
}

void AMyBondageLifePlayerController::HandleFriendPanelOpenChanged(bool bIsOpen)
{
	bFriendPanelOpen = bIsOpen;

	if (bIsOpen)
	{
		// Opening the list pulls the latest data so a recent friend shows up.
		if (UGameInstance* GameInstance = GetGameInstance())
		{
			if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
			{
				Account->RefreshFriendsFromServer();
			}
		}
	}

	RefreshChatInputState();
}

void AMyBondageLifePlayerController::HandleAddFriendRequested(const AMyBondageLifeCharacter* Target)
{
	if (!Target)
	{
		return;
	}

	const APlayerState* TargetState = Target->GetPlayerState();
	if (!TargetState || TargetState->GetPlayerName().IsEmpty())
	{
		return;
	}

	// Server-backed friend request (the P2P prototype RPC is no longer used).
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			PendingAddFriendName = Target->GetCharacterName().IsEmpty()
				? TargetState->GetPlayerName()
				: Target->GetCharacterName().ToString();
			Account->RequestAddFriend(TargetState->GetPlayerName());
		}
	}

	// Sender feedback: local system line plus closing the inspected panel.
	const FString TargetName = Target->GetCharacterName().IsEmpty()
		? TargetState->GetPlayerName()
		: Target->GetCharacterName().ToString();

	if (ChatWidget)
	{
		// "已向[xxx]发送好友请求"
		ChatWidget->AddSystemMessage(FString::Printf(
			TEXT("\u5DF2\u5411[%s]\u53D1\u9001\u597D\u53CB\u8BF7\u6C42"), *TargetName));
	}

	if (PlayerInfoWidget)
	{
		PlayerInfoWidget->SetPanelOpen(false);
	}
}

void AMyBondageLifePlayerController::HandleFriendRequestAnswered(bool bAccepted)
{
	UE_LOG(LogMyBondageLife, Log, TEXT("Friends: answering request from '%s' (accepted=%d)."),
		*PendingRequesterAccount, bAccepted ? 1 : 0);

	bFriendRequestPending = false;
	RefreshChatInputState();

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			const FString RequestId = FriendListWidget ? FriendListWidget->GetPendingRequestId() : FString();
			Account->RespondToFriendRequest(RequestId, bAccepted, PendingRequesterName);
		}
	}

	if (bAccepted)
	{
		// The requester is added locally straight away; the other side learns about
		// it through ClientFriendRequestAnswered.
		if (UGameInstance* GameInstance = GetGameInstance())
		{
			if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
			{
				FMyBondageLifeFriendEntry Entry;
				Entry.AccountName = PendingRequesterAccount;
				Entry.CharacterName = PendingRequesterName;
				Entry.CharacterClass = PendingRequesterClass;
				Entry.bOnline = true;
				Account->AddFriend(Entry);
			}
		}
	}

	// PendingRequesterName / Account are cleared by HandleFriendAnswerFinished once
	// the backend replies.
}

void AMyBondageLifePlayerController::ServerSendFriendRequest_Implementation(const FString& TargetAccountName)
{
	{
	}

	UWorld* World = GetWorld();
	if (!World || TargetAccountName.IsEmpty())
	{
		return;
	}

	// Identity of the requester, taken from the replicated character.
	FString RequesterName = TEXT("---");
	int32 RequesterClass = 1;
	if (const AMyBondageLifeCharacter* RequesterCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		if (!RequesterCharacter->GetCharacterName().IsEmpty())
		{
			RequesterName = RequesterCharacter->GetCharacterName().ToString();
		}
		RequesterClass = RequesterCharacter->GetCharacterClass();
	}

	const FString RequesterAccount = PlayerState ? PlayerState->GetPlayerName() : FString();

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		AMyBondageLifePlayerController* OtherController = Cast<AMyBondageLifePlayerController>(It->Get());
		if (!OtherController || OtherController == this)
		{
			continue;
		}

		if (OtherController->PlayerState && OtherController->PlayerState->GetPlayerName() == TargetAccountName)
		{
			OtherController->ClientFriendRequestReceived(RequesterAccount, RequesterName, RequesterClass);
			return;
		}
	}

	UE_LOG(LogMyBondageLife, Warning, TEXT("Friends: target '%s' is not in this session."), *TargetAccountName);
}

void AMyBondageLifePlayerController::ServerAnswerFriendRequest_Implementation(const FString& RequesterAccountName, bool bAccepted)
{
	{
	}

	UWorld* World = GetWorld();
	if (!World || RequesterAccountName.IsEmpty())
	{
		return;
	}

	// Identity of the player answering.
	FString AnswererName = TEXT("---");
	int32 AnswererClass = 1;
	if (const AMyBondageLifeCharacter* AnswererCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		if (!AnswererCharacter->GetCharacterName().IsEmpty())
		{
			AnswererName = AnswererCharacter->GetCharacterName().ToString();
		}
		AnswererClass = AnswererCharacter->GetCharacterClass();
	}

	const FString AnswererAccount = PlayerState ? PlayerState->GetPlayerName() : FString();

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		AMyBondageLifePlayerController* OtherController = Cast<AMyBondageLifePlayerController>(It->Get());
		if (!OtherController || OtherController == this)
		{
			continue;
		}

		if (OtherController->PlayerState && OtherController->PlayerState->GetPlayerName() == RequesterAccountName)
		{
			OtherController->ClientFriendRequestAnswered(AnswererAccount, AnswererName, AnswererClass, bAccepted);
			return;
		}
	}
}

void AMyBondageLifePlayerController::ClientFriendRequestReceived_Implementation(const FString& RequesterAccountName, const FString& RequesterCharacterName, int32 RequesterClass)
{
	PendingRequesterAccount = RequesterAccountName;
	PendingRequesterName = RequesterCharacterName;
	PendingRequesterClass = RequesterClass;

	if (FriendListWidget)
	{
		// Message center owns request prompts now (no auto popup).
	}


	// The dialog takes the mouse and freezes the character until it is answered.
	bFriendRequestPending = true;
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::ClientFriendRequestAnswered_Implementation(const FString& AnswererAccountName, const FString& AnswererCharacterName, int32 AnswererClass, bool bAccepted)
{
	if (!bAccepted)
	{
		UE_LOG(LogMyBondageLife, Log, TEXT("Friends: '%s' declined the request."), *AnswererCharacterName);
		return;
	}

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			FMyBondageLifeFriendEntry Entry;
			Entry.AccountName = AnswererAccountName;
			Entry.CharacterName = AnswererCharacterName;
			Entry.CharacterClass = AnswererClass;
			Entry.bOnline = true;
			Account->AddFriend(Entry);
		}
	}
}

void AMyBondageLifePlayerController::RefreshFriendPresence()
{
	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeAccountSubsystem* Account = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;

	{
	}

	UWorld* World = GetWorld();
	if (!Account || !World)
	{
		return;
	}

	// Prototype presence: a friend counts as online when a character with that
	// account name exists in the current session.
	for (const FMyBondageLifeFriendEntry& Friend : Account->GetFriends())
	{
		bool bOnline = false;

		for (TActorIterator<AMyBondageLifeCharacter> It(World); It; ++It)
		{
			const AMyBondageLifeCharacter* FriendCharacter = *It;
			const APlayerState* OwnerState = FriendCharacter ? FriendCharacter->GetPlayerState() : nullptr;
			if (OwnerState && OwnerState->GetPlayerName() == Friend.AccountName)
			{
				bOnline = true;
				break;
			}
		}

		Account->SetFriendOnline(Friend.AccountName, bOnline);
	}
}

// ---------------------------------------------------------------------------
// Login -> session identity
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::HandleLoginCompleted()
{
	HideLogin();

	ApplyAccountNameToPlayerState();
	ShowMainScene();
}

void AMyBondageLifePlayerController::ApplyAccountNameToPlayerState()
{
	{
	}

	UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UMyBondageLifeAccountSubsystem* Account = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;

	if (!Account || !Account->IsLoggedIn())
	{
		return;
	}

	// A listen server hosts several players but has a single account subsystem:
	// only the owning client may push its own name, otherwise the host's identity
	// would be applied to every other player.
	if (!IsLocalPlayerController())
	{
		return;
	}

	// On a client this becomes ServerChangeName, so the name replicates to every
	// other player's game state and shows up on their nameplates.
	SetName(Account->GetAccountName());

	// 把自己的账号写到角色（服务端执行并复制给所有人），供好友面板/规则判定使用。
	if (HasAuthority())
	{
		if (AMyBondageLifeCharacter* NamedCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
		{
			NamedCharacter->SetAccountNameFree(Account->GetAccountName());
		}
	}
	else
	{
		ServerAssignAccount(Account->GetAccountName());
	}

	ApplyCharacterNameToPawn();

	// 把账号名同步到角色（好友衣柜按账号查找目标角色用）。
	if (AMyBondageLifeCharacter* BondageCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		// 优先 PlayerState 名字（服务器已把每个玩家的 SetName 同步过来）；
		// 只有本机玩家且 PlayerState 还没名字时才用本机账号兜底，
		// 否则服务器上的 AccountSubsystem 会把主机账号写到所有角色上。
		FString LoginAccount = PlayerState ? PlayerState->GetPlayerName() : FString();
		if (LoginAccount.IsEmpty() && IsLocalPlayerController())
		{
			if (const UMyBondageLifeAccountSubsystem* AccountSub = GetGameInstance()
				? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
			{
				LoginAccount = AccountSub->GetAccountName();
			}
		}

		if (!LoginAccount.IsEmpty())
		{
			BondageCharacter->SetAccountNameFree(LoginAccount);
		}
	}

	// Remote players change our wardrobe through the service: poll it.
	if (UWorld* SyncWorld = GetWorld())
	{
		SyncWorld->GetTimerManager().SetTimer(RestraintSyncTimer, this,
			&AMyBondageLifePlayerController::SyncRestraintsFromServer, 5.0f, true);
	}

	// Restore the worn restraints on the freshly possessed pawn.
	PushRestraintsToPawn();
}

void AMyBondageLifePlayerController::ApplyCharacterNameToPawn()
{
	// Same reason as above: only the local player may publish its identity.
	if (!IsLocalPlayerController())
	{
		return;
	}

	UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UMyBondageLifeAccountSubsystem* Account = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;

	if (!Account || !Account->IsLoggedIn())
	{
		return;
	}

	const FString RoleName = Account->GetCharacterName();
	if (RoleName.IsEmpty())
	{
		return;
	}

	const int32 RoleClass = FMath::Clamp(Account->GetCharacterClass(), 1, 4);

	// Account creation date, only used once the backend returned a real value.
	const FDateTime CreatedAt = Account->GetCreatedAt();
	const int64 CreatedAtUnix = (CreatedAt.GetYear() > 2000) ? CreatedAt.ToUnixTimestamp() : 0;

	// Applied locally right away, then again on the server so it replicates to
	// every other client's nameplate and inspect panel.
	if (AMyBondageLifeCharacter* PlayerCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		PlayerCharacter->SetCharacterIdentity(FText::FromString(RoleName), RoleClass, CreatedAtUnix, Account->GetHeightScale(), Account->GetHairIndex());
		if (Account) { PlayerCharacter->SetMakeupIndexPublic(Account->GetMakeupIndex()); PlayerCharacter->SetEyeIndexPublic(Account->GetEyeIndex()); PlayerCharacter->SetBodyProportionsPublic(Account->GetBreastIndex(), Account->GetWaistIndex(), Account->GetThighIndex()); PlayerCharacter->SetSkinColorIndexPublic(Account->GetSkinColorIndex()); } PlayerCharacter->SetPoseTypes(Account->GetIdlePose(), Account->GetWalkPose());
	}

	ServerSetCharacterInfo(RoleName, RoleClass, CreatedAtUnix, Account->GetHeightScale(), Account->GetHairIndex());
}

void AMyBondageLifePlayerController::ServerSetCharacterInfo_Implementation(const FString& NewCharacterName, int32 NewCharacterClass, int64 NewCreatedAtUnix, float NewHeightScale, int32 NewHairIndex)
{
	if (AMyBondageLifeCharacter* PlayerCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		PlayerCharacter->SetCharacterIdentity(FText::FromString(NewCharacterName), NewCharacterClass, NewCreatedAtUnix, NewHeightScale, NewHairIndex);
	}

	// The name has just arrived, so this is the first moment the join notice can
	// show the right name. Only the first call announces, and only while actually
	// inside a room (the menu level also possesses a pawn).
	const UMyBondageLifeSessionSubsystem* Session = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>()
		: nullptr;
	const bool bInRoom = Session && Session->IsInSession();

	// The host creates the room itself, so it does not announce its own arrival.
	if (bInRoom && GetNetMode() != NM_DedicatedServer && !bJoinNoticeSent && !IsLocalPlayerController())
	{
		bJoinNoticeSent = true;

		// Cached for the leave notice: by then the pawn is already destroyed.
		JoinNoticeName = GetDisplayCharacterName();

		BroadcastSystemMessage(FString::Printf(TEXT("\uFF08%s\u52A0\u5165\u4E86\u623F\u95F4\uFF09"), *JoinNoticeName));
	}
}

void AMyBondageLifePlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (AMyBondageLifeCharacter* BondageCharacter = Cast<AMyBondageLifeCharacter>(InPawn))
	{
		FString LoginAccount = PlayerState ? PlayerState->GetPlayerName() : FString();
		if (LoginAccount.IsEmpty() && IsLocalPlayerController())
		{
			if (const UMyBondageLifeAccountSubsystem* AccountSub = GetGameInstance()
				? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
			{
				LoginAccount = AccountSub->GetAccountName();
			}
		}

		if (!LoginAccount.IsEmpty())
		{
			BondageCharacter->SetAccountNameFree(LoginAccount);
		}
	}

	// 本地玩家上线时，把账号里保存的身体比例（含肩宽）应用到角色；
	// 否则角色会一直用默认值，直到打开衣柜手动改一次。
	if (IsLocalController())
	{
		if (AMyBondageLifeCharacter* LocalCharacter = Cast<AMyBondageLifeCharacter>(InPawn))
		{
			if (const UMyBondageLifeAccountSubsystem* AccountSub = GetGameInstance()
				? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
			{
				LocalCharacter->SetBodyProportions(AccountSub->GetBreastIndex(), AccountSub->GetWaistIndex(), AccountSub->GetThighIndex(), AccountSub->GetShoulderIndex());
				// 同步给服务端：否则服务端角色仍是默认值，复制回来会覆盖掉本地设置。
				LocalCharacter->ServerSetBodyProportions(AccountSub->GetBreastIndex(), AccountSub->GetWaistIndex(), AccountSub->GetThighIndex(), AccountSub->GetShoulderIndex());
				LocalCharacter->SetButtIndex(AccountSub->GetButtIndex());
				LocalCharacter->ServerSetButtIndex(AccountSub->GetButtIndex());
			}
		}
	}


	ApplyCharacterNameToPawn();
	// Remote players change our wardrobe through the service: poll it.
	if (UWorld* SyncWorld = GetWorld())
	{
		SyncWorld->GetTimerManager().SetTimer(RestraintSyncTimer, this,
			&AMyBondageLifePlayerController::SyncRestraintsFromServer, 5.0f, true);
	}

	// Restore the worn restraints on the freshly possessed pawn.
	PushRestraintsToPawn();

	if (!IsLocalPlayerController())
	{
		return;
	}

	// Possession also happens after a travel, where the input mode set on the
	// previous world no longer applies: restore the mapping contexts and hand the
	// mouse back to the game so the look axis keeps working.
	EnsureInputSetup();

	// 门状态拉取完成后应用到关卡里的所有门。
	if (UGameInstance* DoorGI = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* DoorAccount = DoorGI->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			DoorAccount->OnDoorsChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::ApplyDoorStates);
		}
	}


	// 统一字体：登录/菜单/游戏内控件都会在此后创建，用低频轮询持续覆盖。
	// The engine's ignore counters live on the controller and survive a travel, so
	// clear them before the input mode is applied for the new pawn.
	bGameplayInputBlocked = false;
	ResetIgnoreMoveInput();
	ResetIgnoreLookInput();

	// A pose requested from the main menu applies as soon as we have a character.
	if (bRestraintPosePending)
	{
		bRestraintPosePending = false;

		if (AMyBondageLifeCharacter* PossessedCharacter = Cast<AMyBondageLifeCharacter>(InPawn))
		{
			if (HasAuthority())
			{
				PossessedCharacter->SetRestraintPose(true);
			}
			else
			{
				ServerSetRestraintPose(true);
			}
		}
	}

	RefreshChatInputState();
}

void AMyBondageLifePlayerController::AcknowledgePossession(APawn* InPawn)
{
	Super::AcknowledgePossession(InPawn);
	PushRestraintsToPawn();
	AMyBondageLifeCharacter* BodyPawn = Cast<AMyBondageLifeCharacter>(InPawn);
	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (IsLocalPlayerController() && BodyPawn && Account && Account->IsLoggedIn())
	{
		BodyPawn->ApplyBodyPreset(Account->GetBodyProfile());
	}
}

void AMyBondageLifePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UUserWidget* Panel = RoomLightPanel.Get())
	{
		Panel->RemoveFromParent();
		RoomLightPanel.Reset();
	}
	RemoveHandItemTargetMarker();
	CloseTicketConfirmation();
	ClearTractionChains();
	// 房主关闭游戏时，尽量先通知所有客机，避免它们进入重连等待。
	if (IsLocalPlayerController() && HasAuthority())
	{
		if (UGameInstance* HostGameInstance = GetGameInstance())
		{
			if (UMyBondageLifeSessionSubsystem* HostSession = HostGameInstance->GetSubsystem<UMyBondageLifeSessionSubsystem>())
			{
				if (HostSession->IsHosting() && GetWorld())
				{
					for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
					{
						if (AMyBondageLifePlayerController* OtherController = Cast<AMyBondageLifePlayerController>(It->Get()))
						{
							if (!OtherController->IsLocalController())
							{
								OtherController->ClientHostLeftRoom();
							}
						}
					}
				}
			}
		}
	}


	// Best effort: tell the service this account is leaving so friends see it offline
	// without waiting for the presence window.
	if (IsLocalPlayerController())
	{
		if (UGameInstance* GameInstance = GetGameInstance())
		{
			if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
			{
				Account->OnRestraintsChanged.RemoveDynamic(this, &AMyBondageLifePlayerController::HandleRestraintsChanged);
				Account->OnHandItemChanged.RemoveDynamic(this, &AMyBondageLifePlayerController::HandleHandItemChanged);
				Account->OnSystemChatMessage.RemoveDynamic(this, &AMyBondageLifePlayerController::HandleSystemChatMessage);
				Account->SendPresenceOffline();
			}
			if (UMyBondageLifeAudioSubsystem* Audio = GameInstance->GetSubsystem<UMyBondageLifeAudioSubsystem>())
			{
				Audio->SetEarOccluded(false);
			}
		}
	}

	// The host announces the departure before this controller goes away, so the
	// remaining players see who left.
	if (HasAuthority() && bJoinNoticeSent && !IsLocalPlayerController())
	{
		// The pawn and player state are already gone here, so use the cached name.
		const FString LeaveName = JoinNoticeName.IsEmpty() ? GetDisplayCharacterName() : JoinNoticeName;
		BroadcastSystemMessage(FString::Printf(TEXT("\uFF08%s\u79BB\u5F00\u4E86\u623F\u95F4\uFF09"), *LeaveName));
	}

	// 关闭并释放任务面板，避免跨世界残留引用。
	if (QuestPanelWidget)
	{
		QuestPanelWidget->RemoveFromParent();
		QuestPanelWidget = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

// ---------------------------------------------------------------------------
// AActor / APlayerController
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalPlayerController())
	{
		return;
	}

	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAudioSubsystem* Audio = GameInstance->GetSubsystem<UMyBondageLifeAudioSubsystem>())
		{
			Audio->BindToWorld(*GetWorld());
		}
	}

	// Movement / look / jump mapping contexts must exist in every world (menu and
	// game), otherwise the pawn ignores the mouse after a travel.
	EnsureInputSetup();

	// 统一字体：登录/菜单/游戏内控件都会在此后创建，用低频轮询持续覆盖。
	const UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeAccountSubsystem* Account = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	const UMyBondageLifeSessionSubsystem* Session = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeSessionSubsystem>()
		: nullptr;

	const bool bLoggedIn = Account && Account->IsLoggedIn();
	const bool bInSession = Session && Session->IsInSession();

	if (Account)
	{
		Account->OnRestraintsChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleRestraintsChanged);
	}

	// Fresh world: make sure no stale move/look ignore survives the travel.
	bGameplayInputBlocked = false;
	ResetIgnoreMoveInput();
	ResetIgnoreLookInput();

	// Publish the identity before deciding what to show, so the pawn already has
	// the right name when the world appears.
	ApplyAccountNameToPlayerState();

	if (bInSession)
	{
		if (bLoggedIn)
		{
			Account->RefreshRestraints();
		}

		// Nameplates and the chat box only exist while in a room.
		// The HUD hosts must exist before anything is placed inside them.
		ShowMainHud();
		ShowHudEntries();

		ShowNameplateLayer();
		if (UMyBondageLifeAccountSubsystem* OutfitAccount = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
		{
			OutfitAccount->OnOutfitsChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleOutfitsChanged);
			OutfitAccount->RefreshOutfits(FString());
			OutfitAccount->OnAccountOutfitsChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleAccountOutfitsChanged);
			OutfitAccount->OnSkinChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleSkinChanged);
			OutfitAccount->OnHandItemChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleHandItemChanged);
			OutfitAccount->RefreshHandItem();
			PushSkinToPawn();
			PushHandItemToPawn();

			if (UWorld* OutfitWorld = HasAuthority() ? GetWorld() : nullptr)
			{
				OutfitWorld->GetTimerManager().SetTimer(OutfitPollTimer, this,
					&AMyBondageLifePlayerController::PollOtherOutfits, 5.0f, true);
			}
		}

		ShowChat();
		ShowPlayerInfo();
		ShowFriendList();
		ShowWardrobeButton();
	ShowMessageHud();
		ShowWardrobe();
		ShowHostInfo();

		RefreshChatInputState();
	}
	else if (bLoggedIn)
	{
		ShowMainScene();
	}
	else
	{
		ShowLogin();
	}
}

void AMyBondageLifePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();


	if (!InputComponent)
	{
		return;
	}

	// R：靠近椅子时坐下 / 起身（家具相关交互统一用 R）
	InputComponent->BindKey(EKeys::R, IE_Pressed, this,
		&AMyBondageLifePlayerController::HandleSitKeyPressed);

	// T：靠近门时锁门 / 解锁（仅房主）
	InputComponent->BindKey(EKeys::T, IE_Pressed, this,
		&AMyBondageLifePlayerController::HandleDoorLockKeyPressed);

	// 挣扎 QTE：WASD / 方向键（平时不影响移动，仅 QTE 激活时响应）
	InputComponent->BindKey(EKeys::W, IE_Pressed, this, &AMyBondageLifePlayerController::HandleStruggleKeyPressed);
	InputComponent->BindKey(EKeys::A, IE_Pressed, this, &AMyBondageLifePlayerController::HandleStruggleKeyPressed);
	InputComponent->BindKey(EKeys::S, IE_Pressed, this, &AMyBondageLifePlayerController::HandleStruggleKeyPressed);
	InputComponent->BindKey(EKeys::D, IE_Pressed, this, &AMyBondageLifePlayerController::HandleStruggleKeyPressed);
	InputComponent->BindKey(EKeys::Up, IE_Pressed, this, &AMyBondageLifePlayerController::HandleStruggleKeyPressed);
	InputComponent->BindKey(EKeys::Down, IE_Pressed, this, &AMyBondageLifePlayerController::HandleStruggleKeyPressed);
	InputComponent->BindKey(EKeys::Left, IE_Pressed, this, &AMyBondageLifePlayerController::HandleStruggleKeyPressed);
	InputComponent->BindKey(EKeys::Right, IE_Pressed, this, &AMyBondageLifePlayerController::HandleStruggleKeyPressed);

	// G：靠近好友时打开对方拘束页（人际交互，保持不变）
	InputComponent->BindKey(EKeys::G, IE_Pressed, this,
		&AMyBondageLifePlayerController::HandleFriendInteractKeyPressed);

	// Space：取消拘束穿戴
	InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this,
		&AMyBondageLifePlayerController::CancelBondage);

	// Z：表情动作面板
	InputComponent->BindKey(EKeys::Z, IE_Pressed, this,
		&AMyBondageLifePlayerController::HandleEmoteKeyPressed);

	// ESC：先关细节面板，再关规则面板
	// ESC 统一由 ToggleGameMenu 处理（面板 → 衣柜/好友/信息 → 退出菜单）。

	// 坐着时按任意移动键起身（只起身，不会触发坐下）
	InputComponent->BindKey(EKeys::W, IE_Pressed, this, &AMyBondageLifePlayerController::HandleStandUpOnMove);
	InputComponent->BindKey(EKeys::A, IE_Pressed, this, &AMyBondageLifePlayerController::HandleStandUpOnMove);
	InputComponent->BindKey(EKeys::S, IE_Pressed, this, &AMyBondageLifePlayerController::HandleStandUpOnMove);
	InputComponent->BindKey(EKeys::D, IE_Pressed, this, &AMyBondageLifePlayerController::HandleStandUpOnMove);

	if (UWorld* World = GetWorld())
	{
	GetWorld()->GetTimerManager().SetTimer(OutlineTimer, FTimerDelegate::CreateUObject(this, &AMyBondageLifePlayerController::UpdateOutlineTrace), 0.2f, true);
	GetWorld()->GetTimerManager().SetTimer(OutlineTimer, FTimerDelegate::CreateUObject(this, &AMyBondageLifePlayerController::UpdateOutlineTrace), 0.2f, true);
	GetWorld()->GetTimerManager().SetTimer(BgmProximityTimer, FTimerDelegate::CreateUObject(this, &AMyBondageLifePlayerController::UpdateBgmProximity), 0.25f, true);

		// 拘束染色：低频重申，保证远端一定拿到最新颜色
		World->GetTimerManager().SetTimer(RestraintColorSyncTimer, this,
			&AMyBondageLifePlayerController::PushRestraintColors, 2.0f, true);
	}

	// Escape: the in-game menu (or closes whatever is on top).
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AMyBondageLifePlayerController::ToggleGameMenu);

	// Enter: open the chat input box. The chat widget itself submits on Enter.
	InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &AMyBondageLifePlayerController::HandleChatEnterPressed);

	// 个人信息面板：C 键与底部入口同效。
	InputComponent->BindKey(EKeys::C, IE_Pressed, this, &AMyBondageLifePlayerController::HandlePlayerInfoKeyPressed);

	// 好友列表面板：V 键与底部入口同效（A 是移动键，不占用）。
	InputComponent->BindKey(EKeys::V, IE_Pressed, this, &AMyBondageLifePlayerController::HandleFriendListKeyPressed);

	// 衣柜面板：B 键与底部入口同效。
	InputComponent->BindKey(EKeys::B, IE_Pressed, this, &AMyBondageLifePlayerController::HandleWardrobeKeyPressed);

	// 遥控器面板：M 键与底部入口同效。
	InputComponent->BindKey(EKeys::M, IE_Pressed, this, &AMyBondageLifePlayerController::HandleRemoteKeyPressed);

	// N：商店（与其它面板相同：绑定键 + 状态开关）
	// The viewport console handles its shortcut before player input.
	TArray<FKey>& ConsoleKeys = GetMutableDefault<UInputSettings>()->ConsoleKeys;
	if (ConsoleKeys.Remove(EKeys::Tilde) > 0)
	{
		ConsoleKeys.AddUnique(EKeys::F12);
	}
	// The grave/tilde key switches the two quest overlays.
	InputComponent->BindKey(EKeys::Tilde, IE_Pressed, this,
		&AMyBondageLifePlayerController::ToggleQuestOverlay);
	InputComponent->BindKey(FInputChord(EKeys::Tilde, EModifierKey::Shift), IE_Pressed, this,
		&AMyBondageLifePlayerController::ToggleQuestOverlay);

	InputComponent->BindKey(EKeys::X, IE_Pressed, this,
		&AMyBondageLifePlayerController::HandleQuestKeyPressed);

	InputComponent->BindKey(EKeys::N, IE_Pressed, this,
		&AMyBondageLifePlayerController::HandleShopKeyPressed);

	InputComponent->BindKey(EKeys::Q, IE_Pressed, this, &AMyBondageLifePlayerController::HandleMessageKeyPressed);

	// 束缚姿势改由装备的拘束（UpAnmi）驱动，F9 临时开关已移除。

	// F: inspect the nearby player.
	InputComponent->BindKey(EKeys::F, IE_Pressed, this, &AMyBondageLifePlayerController::HandleInspectPressed);

	// Alt: temporarily free the mouse so the chat scrollbar can be dragged.
	InputComponent->BindKey(EKeys::LeftAlt, IE_Pressed, this, &AMyBondageLifePlayerController::HandleAltPressed);
	InputComponent->BindKey(EKeys::LeftAlt, IE_Released, this, &AMyBondageLifePlayerController::HandleAltReleased);
	InputComponent->BindKey(EKeys::RightAlt, IE_Pressed, this, &AMyBondageLifePlayerController::HandleAltPressed);
	InputComponent->BindKey(EKeys::RightAlt, IE_Released, this, &AMyBondageLifePlayerController::HandleAltReleased);

	// Hand item interaction: click the aimed other player.
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AMyBondageLifePlayerController::HandleHandItemLeftPressed);
	InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AMyBondageLifePlayerController::HandleHandItemRightPressed);
}

void AMyBondageLifePlayerController::PlayerTick(float DeltaTime)
{
	// 蒙眼时看不到其他玩家头顶的名字。
	if (NameplateLayer)
	{
		const AMyBondageLifeCharacter* LocalCharacter = Cast<AMyBondageLifeCharacter>(GetPawn());
		const bool bBlind = LocalCharacter && LocalCharacter->GetBlindLevel() > 0;
		NameplateLayer->SetVisibility(bBlind ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	Super::PlayerTick(DeltaTime);

	if (IsLocalPlayerController())
	{
		if (const UGameInstance* GameInstance = GetGameInstance())
		{
			if (UMyBondageLifeAudioSubsystem* Audio = GameInstance->GetSubsystem<UMyBondageLifeAudioSubsystem>())
			{
				const AMyBondageLifeCharacter* AudioListenerPawn = Cast<AMyBondageLifeCharacter>(GetPawn());
				Audio->SetEarOccluded(AudioListenerPawn && AudioListenerPawn->HasEarOcclusion());
			}
		}
	}

	// Project every character's head each frame: the plate position is derived from
	// the projection only, so it cannot drift when the camera rotates.
	if (NameplateLayer)
	{
		NameplateLayer->UpdateNameplates();
	}

	const auto* FurnitureSession = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr;
	if (!PendingFurnitureKey.IsEmpty() || (FurnitureSession && FurnitureSession->IsDedicatedConnection()))
	{
		ApplyFurnitureState();
	}

	SyncFurnitureCameraPostProcess();
	// 任务 BoundMove：手/腿受限且正在移动时，每满 1 秒上报一次。
	if (const AMyBondageLifeCharacter* BoundCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		const bool bBound = BoundCharacter->IsArmsRestrained() || BoundCharacter->GetLegActive();
		const bool bMoving = BoundCharacter->GetVelocity().SizeSquared2D() > 400.0f;
		if (bBound && bMoving)
		{
			BoundMoveAccum += GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.0f;
			if (BoundMoveAccum >= 1.0f)
			{
				BoundMoveAccum -= 1.0f;
				if (UMyBondageLifeAccountSubsystem* QuestAccount = GetGameInstance()
					? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
				{
					QuestAccount->ReportQuestProgress(TEXT("BoundMove"));
				}
			}
		}
		else
		{
			BoundMoveAccum = 0.0f;
		}
	}

	UpdateFurnitureProximity();
	// 兜底：实时事件可能丢失，定期向服务端对账牵引状态。
	TractionReconcileSeconds += DeltaTime;
	if (TractionReconcileSeconds >= 1.0f)
	{
		TractionReconcileSeconds = 0.0f;
		if (UMyBondageLifeAccountSubsystem* TractionAccount = GetGameInstance()
			? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
		{
			TractionAccount->RefreshTractionState();
		}
	}

	ApplyKneelState();
	UpdateTractionFollow(DeltaTime);
	UpdateTractionChains(DeltaTime);

	UpdateNearbyCharacter();
	UpdateHandItemInteraction();
	TickRoomHeartbeat();
}

void AMyBondageLifePlayerController::TickRoomHeartbeat()
{
	// A killed host never sends a "goodbye" and UDP does not report the dead socket
	// quickly, so the client keeps its own keepalive and leaves when the answers stop.
	if (!IsLocalPlayerController() || GetNetMode() != NM_Client)
	{
		return;
	}

	UMyBondageLifeSessionSubsystem* Session = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>()
		: nullptr;
	if (!Session || !Session->IsInSession())
	{
		return;
	}

	const double Now = FPlatformTime::Seconds();

	// Start the clock the first time this controller ticks inside a room.
	if (LastHostAckSeconds <= 0.0)
	{
		LastHostAckSeconds = Now;
	}

	if (Now - LastHeartbeatSentSeconds >= 1.0)
	{
		LastHeartbeatSentSeconds = Now;
		ServerRoomHeartbeat(LastRoomInfoRevision);
	}

	const double HeartbeatTimeout = Session->IsDedicatedConnection() ? 12.0 : 4.0;
	if (Now - LastHostAckSeconds > HeartbeatTimeout)
	{
		LastHostAckSeconds = Now;
		UE_LOG(LogMyBondageLife, Warning, TEXT("Session: no answer from the host for %.0fs, trying to reconnect."), HeartbeatTimeout);
		Session->NotifyConnectionLost();
	}
}

void AMyBondageLifePlayerController::ServerRoomHeartbeat_Implementation(uint32 KnownRoomInfoRevision)
{
	ClientRoomHeartbeatAck();
	const auto* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr;
	if (Session && Session->IsHosting() && Session->IsInSession()
		&& Session->GetRoomInfoRevision() != KnownRoomInfoRevision)
	{
		ClientSyncRoomInfo(Session->GetRoomInfoRevision(), Session->GetRoomName(), Session->GetRoomDescription(),
			Session->GetMaxPlayers(), Session->GetRoomLanguage(), Session->GetRoomVisitMode(), Session->GetRoomAdminsCsv());
	}
}

void AMyBondageLifePlayerController::ClientSyncRoomInfo_Implementation(uint32 Revision, const FString& Name,
	const FString& Description, int32 MaxPlayers, const FString& Language, int32 VisitMode, const FString& Admins)
{
	auto* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr;
	if (Session && Session->IsInSession() && !Session->IsHosting() && Revision >= LastRoomInfoRevision)
	{
		LastRoomInfoRevision = Revision;
		Session->SetJoinedRoomInfo(Name, MaxPlayers);
		Session->SetRoomDescription(Description);
		Session->SetRoomDisplayMeta(Language, VisitMode);
		Session->SetRoomOwnerInfo(Session->GetRoomHostAccount(), Admins);
	}
}

void AMyBondageLifePlayerController::ClientRoomHeartbeatAck_Implementation()
{
	LastHostAckSeconds = FPlatformTime::Seconds();
}

bool AMyBondageLifePlayerController::ShouldUseTouchControls() const
{
	if (bForceTouchControls)
	{
		return true;
	}

#if PLATFORM_ANDROID || PLATFORM_IOS
	return true;
#else
	return false;
#endif
}

void AMyBondageLifePlayerController::EnsureInputSetup()
{
	if (!IsLocalPlayerController())
	{
		return;
	}

	UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (!Subsystem)
	{
		return;
	}

	int32 AddedContexts = 0;
	for (UInputMappingContext* Context : DefaultMappingContexts)
	{
		if (Context)
		{
			Subsystem->AddMappingContext(Context, 0);
			++AddedContexts;
		}
	}

	// Desktop additionally needs the contexts that mobile excludes: the mouse look
	// (IMC_MouseLook) lives there, so without it the camera cannot be rotated.
	if (ShouldUseTouchControls())
	{
		for (UInputMappingContext* Context : MobileExcludedMappingContexts)
		{
			if (Context)
			{
				Subsystem->RemoveMappingContext(Context);
			}
		}
	}
	else
	{
		for (UInputMappingContext* Context : MobileExcludedMappingContexts)
		{
			if (Context)
			{
				Subsystem->AddMappingContext(Context, 0);
				++AddedContexts;
			}
		}
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Input: %d mapping context(s) registered."), AddedContexts);
}

// ---------------------------------------------------------------------------
// Friends: server callbacks
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::HandleFriendRequestReceived(const FString& RequestId, const FString& RequesterCharacterName)
{
	PendingRequesterName = RequesterCharacterName;
	PendingRequesterAccount.Empty();

	if (FriendListWidget)
	{
		// Message center owns request prompts now (no auto popup).
	}


	// The dialog takes the mouse and freezes the character until it is answered.
	// Message center handles it: do not freeze the character on a pending request.
	bFriendRequestPending = false;
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::HandleFriendAnswerFinished(bool bAccepted)
{
	bFriendRequestPending = false;
	RefreshChatInputState();

	if (ChatWidget && !PendingRequesterName.IsEmpty())
	{
		ChatWidget->AddSystemMessage(bAccepted
			? FString::Printf(TEXT("\u5DF2\u6DFB\u52A0[%s]\u4E3A\u597D\u53CB"), *PendingRequesterName)
			: FString::Printf(TEXT("\u5DF2\u62D2\u7EDD[%s]\u7684\u597D\u53CB\u8BF7\u6C42"), *PendingRequesterName));
	}

	PendingRequesterName.Reset();
	PendingRequesterAccount.Reset();
	PendingRequesterClass = 1;
}

void AMyBondageLifePlayerController::HandleFriendRequestSent(bool bSucceeded, const FString& TargetAccount)
{
	if (ChatWidget)
	{
		const FString DisplayName = PendingAddFriendName.IsEmpty() ? TargetAccount : PendingAddFriendName;
		ChatWidget->AddSystemMessage(bSucceeded
			? FString::Printf(TEXT("\u5DF2\u5411[%s]\u53D1\u9001\u597D\u53CB\u8BF7\u6C42"), *DisplayName)
			: FString::Printf(TEXT("\u6DFB\u52A0[%s]\u597D\u53CB\u5931\u8D25"), *DisplayName));
	}

	PendingAddFriendName.Reset();
}

// ---------------------------------------------------------------------------
// Wardrobe
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::ShowWardrobe()
{
	if (!IsLocalPlayerController() || WardrobeWidget)
	{
		return;
	}

	if (!WardrobeWidgetClass)
	{
		// Prefer the designed widget blueprint; fall back to the C++ layout.
		UClass* DesignedClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_Wardrobe.WBP_Wardrobe_C"));
		WardrobeWidgetClass = DesignedClass ? DesignedClass : UMyBondageLifeWardrobeWidget::StaticClass();
	}

	WardrobeWidget = CreateWidget<UMyBondageLifeWardrobeWidget>(this, WardrobeWidgetClass);

	// Own wardrobe by default; OpenFriendWardrobe switches it afterwards.
	if (WardrobeWidget)
	{
		WardrobeWidget->EnterFriendMode(FString());
	}
	if (!WardrobeWidget)
	{
		UE_LOG(LogMyBondageLife, Error, TEXT("Wardrobe: could not create the widget."));
		return;
	}

	WardrobeWidget->OnPanelOpenChanged.AddDynamic(this, &AMyBondageLifePlayerController::HandleWardrobeOpenChanged);
	WardrobeWidget->AddToViewport(48);

	// The panel is created with the HUD but must start closed.
	WardrobeWidget->SetPanelOpen(false);
}

void AMyBondageLifePlayerController::HideWardrobe()
{
	// Leaving somebody else's wardrobe must not leak into the next open.
	if (WardrobeWidget)
	{
		WardrobeWidget->ResetToOwnMode();
	}

	if (WardrobeWidget)
	{
		WardrobeWidget->RemoveFromParent();
		WardrobeWidget = nullptr;
	}

	bWardrobeOpen = false;
}

void AMyBondageLifePlayerController::ToggleWardrobe()
{
	if (bInFurniture) { return; }
	if (bTractionFollower || bKneelApplied) { return; }
	if (bClimaxLocked)
	{
		return;
	}

	if (!WardrobeWidget)
	{
		return;
	}

	WardrobeWidget->TogglePanel();
}

void AMyBondageLifePlayerController::HandleWardrobeKeyPressed()
{
	// "B" belongs to the chat text while typing.
	if (bChatTextInput || IsGameMenuOpen())
	{
		return;
	}

	const bool bWasOpen = bWardrobeOpen;
	ToggleWardrobe();
	if (bWardrobeOpen != bWasOpen)
	{
		PlayUIShortcutClick();
	}
}

void AMyBondageLifePlayerController::HandleWardrobeOpenChanged(bool bIsOpen)
{
	bWardrobeOpen = bIsOpen;
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::HandleHeightChanged(float NewHeightScale)
{
	// Re-publish the identity so the pawn (and every other client) picks the new size.
	ApplyCharacterNameToPawn();
}

// ---------------------------------------------------------------------------
// Contracts
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::HandleContractRequested(const AMyBondageLifeCharacter* Target, bool bFormal)
{
	if (!Target)
	{
		return;
	}

	const APlayerState* TargetState = Target->GetPlayerState();
	const FString TargetAccount = TargetState ? TargetState->GetPlayerName() : FString();
	if (TargetAccount.IsEmpty())
	{
		return;
	}

	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeAccountSubsystem* Account = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	PendingAddFriendName = Target->GetCharacterName().IsEmpty()
		? TargetAccount
		: Target->GetCharacterName().ToString();

	Account->RequestContract(TargetAccount, bFormal);

	// The request was sent: close the panel only. Removing the widget would also
	// remove the bottom "个人信息（C）" entry for the rest of the session.
	if (PlayerInfoWidget)
	{
		PlayerInfoWidget->SetPanelOpen(false);
	}
}

void AMyBondageLifePlayerController::HandleContractActionFinished(bool bSucceeded, const FString& ErrorCode, int32 Action)
{
	if (ChatWidget)
	{
		// Action: 1 request sent, 2 accepted, 3 dissolved, 4 declined.
		if (Action == 1)
		{
			const FString DisplayName = PendingAddFriendName.IsEmpty() ? TEXT("---") : PendingAddFriendName;

			if (bSucceeded)
			{
				ChatWidget->AddSystemMessage(FString::Printf(
					TEXT("\u5DF2\u5411[%s]\u53D1\u8D77\u5951\u7EA6\u7533\u8BF7"), *DisplayName));
			}
			else if (ErrorCode == TEXT("TARGET_ALREADY_OWNED"))
			{
				ChatWidget->AddSystemMessage(FString::Printf(
					TEXT("[%s]\u5DF2\u7ECF\u62E5\u6709\u4E3B\u4EBA"), *DisplayName));
			}
			else
			{
				ChatWidget->AddSystemMessage(TEXT("\u5951\u7EA6\u7533\u8BF7\u5931\u8D25"));
			}
		}
		else if (Action == 2)
		{
			const FString AcceptedName = !PendingRequesterName.IsEmpty()
				? PendingRequesterName
				: (GetGameInstance() && GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
					? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()->GetLastNotificationCharacterName() : FString());
			ChatWidget->AddSystemMessage(FString::Printf(
				TEXT("已同意[%s]的契约请求"), *(AcceptedName.IsEmpty() ? FString(TEXT("对方")) : AcceptedName)));
		}
		else if (Action == 4)
		{
			const FString DeclinedName = !PendingRequesterName.IsEmpty()
				? PendingRequesterName
				: (GetGameInstance() && GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
					? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()->GetLastNotificationCharacterName() : FString());
			ChatWidget->AddSystemMessage(FString::Printf(
				TEXT("\u5DF2\u62D2\u7EDD[%s]\u7684\u5951\u7EA6\u8BF7\u6C42"), *DeclinedName));
		}
		else if (Action == 3 && bSucceeded)
		{
			ChatWidget->AddSystemMessage(TEXT("\u5DF2\u89E3\u9664\u4E3B\u5974\u5951\u7EA6"));              // 已解除主奴契约
		}
	}

	if (!bSucceeded && ErrorCode == TEXT("TARGET_ALREADY_OWNED"))
	{
		if (UGameInstance* GameInstance = GetGameInstance())
		{
			if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
			{
				Account->MarkAccountOwned(PendingAddFriendName);
			}
		}
	}

	PendingAddFriendName.Reset();

	if (PlayerInfoWidget && IsPlayerInfoOpen())
	{
		PlayerInfoWidget->RefreshContents();
	}
}

void AMyBondageLifePlayerController::HandleContractRequestReceived(const FString& RequestId, const FString& RequesterCharacterName, bool bFormal)
{
	// Remember who asked: the answer message names them.
	PendingRequesterName = RequesterCharacterName;

	if (FriendListWidget)
	{
		// Message center owns request prompts now (no auto popup).
	}

	if (ChatWidget)
	{
		if (bFormal)
		{
			ChatWidget->AddSystemMessage(FString::Printf(
				TEXT("\u6536\u5230\u6765\u81EA[%s]\u7684\u6B63\u5F0F\u5951\u7EA6\u9080\u8BF7"), *RequesterCharacterName));
		}
		else
		{
			ChatWidget->AddSystemMessage(FString::Printf(
				TEXT("\u6536\u5230\u6765\u81EA[%s]\u7684\u5951\u7EA6\u7533\u8BF7"), *RequesterCharacterName));
		}
	}
}

void AMyBondageLifePlayerController::HandleContractRequestAnswered(const FString& RequestId, bool bAccepted)
{
	UGameInstance* GameInstance = GetGameInstance();
	if (UMyBondageLifeAccountSubsystem* Account = GameInstance ? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->RespondToContractRequest(RequestId, bAccepted);
	}

	bFriendRequestPending = false;
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::HandleSocialModalChanged(bool bIsOpen)
{
	bSocialModalOpen = bIsOpen;
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::HandleContractsChanged()
{
	// The friend list carries the contract column, the info panel the button state.
	if (FriendListWidget && IsFriendListOpen())
	{
		FriendListWidget->RefreshFriends();
	}
	if (PlayerInfoWidget && IsPlayerInfoOpen())
	{
		PlayerInfoWidget->RefreshContents();
	}
}

void AMyBondageLifePlayerController::ClientHostLeftRoom_Implementation()
{
	UE_LOG(LogMyBondageLife, Log, TEXT("Session: host left the room, returning to the main menu."));

	if (ChatWidget)
	{
		ChatWidget->AddSystemMessage(TEXT("\u623F\u4E3B\u5DF2\u9000\u51FA\u623F\u95F4"));   // 房主已退出房间
	}

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeSessionSubsystem* Session = GameInstance->GetSubsystem<UMyBondageLifeSessionSubsystem>())
		{
			Session->LeaveRoom();
		}
	}
}

void AMyBondageLifePlayerController::HandleHairChanged(int32 NewHairIndex)
{
	// Re-publish the identity so the pawn (and everyone else) wears the new hair.
	ApplyCharacterNameToPawn();
}

// ---------------------------------------------------------------------------
// Animation test
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::HandleRestraintTestKeyPressed()
{
	ToggleRestraintPose();
}

void AMyBondageLifePlayerController::ToggleRestraintPose()
{
	if (AMyBondageLifeCharacter* TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		const bool bNewState = !TargetCharacter->IsRestraintPoseActive();

		if (HasAuthority())
		{
			TargetCharacter->SetRestraintPose(bNewState);
		}
		else
		{
			ServerSetRestraintPose(bNewState);
		}

		return;
	}

	// No pawn yet (main menu): remember the request and apply it on possession.
	bRestraintPosePending = !bRestraintPosePending;
	UE_LOG(LogMyBondageLife, Log, TEXT("Animation: no pawn yet, restraint pose requested=%d."),
		bRestraintPosePending ? 1 : 0);
}

void AMyBondageLifePlayerController::ServerSetRestraintPose_Implementation(bool bActive)
{
	if (AMyBondageLifeCharacter* TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		TargetCharacter->SetRestraintPose(bActive);
	}
}

void AMyBondageLifePlayerController::PushRestraintsToPawn()
{
	// The listen server's game instance contains the host's wardrobe, so only
	// the owning controller may publish its account's snapshot.
	AMyBondageLifeCharacter* TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (!IsLocalPlayerController() || !TargetCharacter)
	{
		return;
	}

	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeAccountSubsystem* Account = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account || !Account->IsLoggedIn())
	{
		return;
	}

	TMap<int32, FString> Equipped = Account->GetEquippedRestraints();
	Equipped.KeySort(TLess<int32>());

	TArray<int32> Slots;
	TArray<FName> Items;
	TArray<int32> Gears;
	TArray<uint8> OnStates;
	for (const TPair<int32, FString>& Pair : Equipped)
	{
		if (Pair.Value.IsEmpty())
		{
			continue;
		}
		Slots.Add(Pair.Key);
		Items.Add(FName(*Pair.Value));
		Gears.Add(Account->GetEquippedRestraintGear(Pair.Key));
		OnStates.Add(Account->GetEquippedRestraintIsOn(Pair.Key) ? 1 : 0);
	}

	TargetCharacter->SetRestraints(Slots, Items);
	TargetCharacter->SetRestraintGears(Gears);
	TargetCharacter->SetRestraintOnStates(OnStates);
	if (!HasAuthority())
	{
		ServerSetRestraints(Slots, Items);
		ServerSetRestraintGears(Gears);
		ServerSetRestraintOnStates(OnStates);
	}
	PushRestraintColors();
	if (TargetCharacter->IsArmsRestrained() && !Account->GetHandItem().IsEmpty())
	{
		Account->UnequipHandItem();
	}
	PushHandItemToPawn();
}

void AMyBondageLifePlayerController::ServerSetRestraints_Implementation(const TArray<int32>& Slots, const TArray<FName>& Items)
{
	if (AMyBondageLifeCharacter* TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		TargetCharacter->SetRestraints(Slots, Items);
	}
}

void AMyBondageLifePlayerController::ServerSetRestraintGears_Implementation(const TArray<int32>& Gears)
{
	if (AMyBondageLifeCharacter* TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		TargetCharacter->SetRestraintGears(Gears);
	}
}

void AMyBondageLifePlayerController::ServerSetRestraintOnStates_Implementation(const TArray<uint8>& States)
{
	if (AMyBondageLifeCharacter* TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		TargetCharacter->SetRestraintOnStates(States);
	}
}

void AMyBondageLifePlayerController::HandleRestraintsChanged()
{
	PushRestraintsToPawn();
}
void AMyBondageLifePlayerController::OpenFriendWardrobe(const FString& InAccount)
{
	if (InAccount.IsEmpty())
	{
		return;
	}

	UE_LOG(LogMyBondageLife, Warning, TEXT("Wardrobe: open friend %s"), *InAccount);

	HidePlayerInfo();

	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr)
	{
		Account->RefreshRestraintsFor(InAccount);
		Account->RefreshHandItem(InAccount);
	}

	// ShowWardrobe() early-returns when the widget already exists, so handle both cases.
	if (WardrobeWidget)
	{
		WardrobeWidget->EnterFriendMode(InAccount);
		WardrobeWidget->SetPanelOpen(true);
	}
	else
	{
		ShowWardrobe();
		if (WardrobeWidget)
		{
			WardrobeWidget->EnterFriendMode(InAccount);
			WardrobeWidget->SetPanelOpen(true);
		}
	}
}

void AMyBondageLifePlayerController::SyncRestraintsFromServer()
{
	if (!IsLocalPlayerController())
	{
		return;
	}

	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr)
	{
		// Nobody else can push to this client, so poll: another player may have
		// equipped / removed / locked something on us.
		// Polling is only the fallback: the realtime socket pushes changes.
		if (!Account->GetAccountName().IsEmpty() && !Account->IsRealtimeConnected())
		{
			Account->RefreshRestraints();
			Account->RefreshHandItem();
		}
	}
}

void AMyBondageLifePlayerController::ShowWardrobeButton()
{
	if (true)
	{
		// The main HUD owns the wardrobe entry now (shared HUD entry template).
		return;
	}

	if (!IsLocalPlayerController() || WardrobeButtonWidget)
	{
		return;
	}

	if (!WardrobeButtonWidgetClass)
	{
		UClass* DesignedClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_WardrobeEntry.WBP_WardrobeEntry_C"));
		WardrobeButtonWidgetClass = DesignedClass ? DesignedClass : UMyBondageLifeWardrobeButtonWidget::StaticClass();
	}

	WardrobeButtonWidget = CreateWidget<UMyBondageLifeWardrobeButtonWidget>(this, WardrobeButtonWidgetClass);
	if (WardrobeButtonWidget)
	{
		if (!HostInMainHud(TEXT("W_WardrobeEntryHost"), WardrobeButtonWidget))
		{
			WardrobeButtonWidget->AddToViewport(WardrobeButtonZOrder);
			WardrobeButtonWidget->SetPositionInViewport(FVector2D(930.0f, -90.0f), false);
			WardrobeButtonWidget->SetDesiredSizeInViewport(FVector2D(150.0f, 70.0f));
		}
	}
}

void AMyBondageLifePlayerController::ShowPlayerInfoEntry()
{
	if (!IsLocalPlayerController() || PlayerInfoEntryWidget)
	{
		return;
	}

	if (!PlayerInfoEntryWidgetClass)
	{
		UClass* DesignedEntry = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_PlayerInfoEntry.WBP_PlayerInfoEntry_C"));
		PlayerInfoEntryWidgetClass = DesignedEntry ? DesignedEntry : UMyBondageLifePlayerInfoEntryWidget::StaticClass();
	}

	PlayerInfoEntryWidget = CreateWidget<UMyBondageLifePlayerInfoEntryWidget>(this, PlayerInfoEntryWidgetClass);
	if (PlayerInfoEntryWidget)
	{
		PlayerInfoEntryWidget->AddToViewport(PlayerInfoEntryZOrder);
	}
}

// ---------------------------------------------------------------------------
// Message center
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::ShowMessageHud()
{
	if (!IsLocalPlayerController())
	{
		return;
	}

	if (!MessageButtonWidgetClass)
	{
		UClass* DesignedButton = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_MessageButton.WBP_MessageButton_C"));
		MessageButtonWidgetClass = DesignedButton ? DesignedButton : UMyBondageLifeMessageButtonWidget::StaticClass();
	}
	if (!MessageCenterWidgetClass)
	{
		UClass* DesignedCenter = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_MessageCenter.WBP_MessageCenter_C"));
		MessageCenterWidgetClass = DesignedCenter ? DesignedCenter : UMyBondageLifeMessageCenterWidget::StaticClass();
	}


	if (!MessageCenterWidget)
	{
		MessageCenterWidget = CreateWidget<UMyBondageLifeMessageCenterWidget>(this, MessageCenterWidgetClass);
		if (MessageCenterWidget)
		{
			MessageCenterWidget->AddToViewport(60);
			MessageCenterWidget->SetPanelOpen(false);
		}
	}


	// The message entry is created by ShowHudEntries() from the shared HUD entry template.
	if (false)
	{
		MessageButtonWidget = CreateWidget<UMyBondageLifeMessageButtonWidget>(this, MessageButtonWidgetClass);
		if (MessageButtonWidget)
		{
			if (!HostInMainHud(TEXT("W_MessageHost"), MessageButtonWidget))
			{
				MessageButtonWidget->AddToViewport(13);
			}
		}
	}

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->OnNotificationAdded.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleNotificationAdded);
			Account->RefreshNotifications();
		}
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(NotificationPollTimer, this,
			&AMyBondageLifePlayerController::PollNotifications, 12.0f, true);

		World->GetTimerManager().SetTimer(SexLibidoTimer, this,
		&AMyBondageLifePlayerController::TickSexLibido, 3.0f, true);
	}
}

void AMyBondageLifePlayerController::PollNotifications()
{
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->RefreshNotifications();
		}
	}
}

void AMyBondageLifePlayerController::HandleNotificationAdded(const FMyBondageLifeNotification& Notification)
{
	// 主界面（WBP_MainHUD）里自定义的 CreateBoardCastText(Text)：屏幕上给自己一条提示。
	if (MainHudWidget)
	{
		if (UFunction* BoardCastFunction = MainHudWidget->FindFunction(TEXT("CreateBoardCastText")))
		{
			struct FBoardCastParams
			{
				FText Text;
			};

			FBoardCastParams Params;
			Params.Text = FText::FromString(TEXT("\u4F60\u6536\u5230\u4E86\u4E00\u6761\u65B0\u7684\u901A\u77E5"));
			MainHudWidget->ProcessEvent(BoardCastFunction, &Params);
		}
		else
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("HUD: CreateBoardCastText not found on WBP_MainHUD"));
	}
	}

	if (!ChatWidget)
	{
		return;
	}

	FString Kind;
	switch (Notification.Type)
	{
	case EMyBondageLifeNotificationType::FriendRequest:
		Kind = TEXT("\u597D\u53CB\u8BF7\u6C42");
		break;
	case EMyBondageLifeNotificationType::ContractTrial:
		Kind = TEXT("\u7B7E\u8BA2\u4E34\u65F6\u5951\u7EA6");
		break;
	case EMyBondageLifeNotificationType::RomanceRequest:
		Kind = TEXT("\u604B\u4EBA\u7533\u8BF7");
		break;
	case EMyBondageLifeNotificationType::MarriageRequest:
		Kind = TEXT("\u7ED3\u5A5A\u7533\u8BF7");
		break;
	default:
		Kind = TEXT("\u7B7E\u8BA2\u5951\u7EA6");
		break;
	}

	ChatWidget->AddSystemMessage(FString::Printf(
		TEXT("\u6536\u5230\u4E86\u6765\u81EA[%s]\u7684[%s]"), *Notification.CharacterName, *Kind));
}

void AMyBondageLifePlayerController::ToggleMessageCenter()
{
	if (bInFurniture) { return; }
	if (bTractionFollower || bKneelApplied) { return; }
	if (bClimaxLocked)
	{
		return;
	}


	if (!MessageCenterWidget)
	{
		ShowMessageHud();
	}
	if (MessageCenterWidget)
	{
		MessageCenterWidget->TogglePanel();
	}
}

bool AMyBondageLifePlayerController::IsMessageCenterOpen() const
{
	return MessageCenterWidget && MessageCenterWidget->IsPanelOpen();
}

void AMyBondageLifePlayerController::HandleMessageKeyPressed()
{
	// "Q" belongs to the chat text while typing.
	if (bChatTextInput || IsGameMenuOpen())
	{
		return;
	}

	const bool bWasOpen = bMessageCenterOpen;
	ToggleMessageCenter();
	if (bMessageCenterOpen != bWasOpen)
	{
		PlayUIShortcutClick();
	}
}

void AMyBondageLifePlayerController::SetMessageCenterOpen(bool bOpen)
{
	if (bMessageCenterOpen == bOpen)
	{
		return;
	}

	bMessageCenterOpen = bOpen;
	RefreshChatInputState();
}
// ---------------------------------------------------------------------------
// Main HUD
// ---------------------------------------------------------------------------

void AMyBondageLifePlayerController::ShowMainHud()
{
	if (!IsLocalPlayerController())
	{
		return;
	}

	if (!MainHudWidgetClass)
	{
		UClass* DesignedHud = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_MainHUD.WBP_MainHUD_C"));
		MainHudWidgetClass = DesignedHud ? DesignedHud : UMyBondageLifeMainHudWidget::StaticClass();
	}

	if (MainHudWidget)
	{
		return;
	}

	MainHudWidget = CreateWidget<UMyBondageLifeMainHudWidget>(this, MainHudWidgetClass);
	if (MainHudWidget)
	{
		bQuestOverlayManuallyToggled = false;
		SetQuestOverlayVisibility(false);
		MainHudWidget->AddToViewport(11);

		if (UMyBondageLifeAccountSubsystem* QuestAccount = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
		{
			QuestAccount->OnQuestsChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::RefreshQuestHud);
			RefreshQuestHud();
			QuestAccount->RefreshQuests();
		}
		GetWorldTimerManager().SetTimer(QuestRemainTimer, this, &AMyBondageLifePlayerController::UpdateQuestRemainTime, 1.0f, true);
	}
}

bool AMyBondageLifePlayerController::HostInMainHud(FName HostName, UUserWidget* Widget)
{
	if (!MainHudWidget || !Widget)
	{
		return false;
	}

	return MainHudWidget->HostWidget(HostName, Widget);
}

void AMyBondageLifePlayerController::ShowHudEntries()
{
	if (!IsLocalPlayerController() || HudEntries.Num() > 0)
	{
		return;
	}

	// 底栏按钮已由设计器放进 MainHUD：直接找出来绑定，不再动态创建。
	if (MainHudWidget && MainHudWidget->WidgetTree)
	{
		TArray<UWidget*> AllWidgets;
		MainHudWidget->WidgetTree->GetAllWidgets(AllWidgets);

		for (UWidget* Candidate : AllWidgets)
		{
			UMyBondageLifeHudButtonWidget* Button = Cast<UMyBondageLifeHudButtonWidget>(Candidate);
			if (!Button)
			{
				continue;
			}

			if (Button->GetName().Contains(TEXT("Remote"), ESearchCase::IgnoreCase))
			{
				Button->SetEntryAction(EMyBondageLifeHudEntryAction::Remote);
				Button->SetRedDotVisible(false);
			}
			Button->OnClicked.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleHudButtonClicked);
			HudEntries.Add(Button);
		}

		UE_LOG(LogMyBondageLife, Log, TEXT("Hud: bound %d designed button(s)."), HudEntries.Num());
	}
	// HUD 建立后同步一次规则（决定 W_RuleInfoButton 是否置灰）
	if (UMyBondageLifeAccountSubsystem* HudRuleAccount = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		HudRuleAccount->RefreshRules();
		HudRuleAccount->OnRomanceActionFailed.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleRomanceFailed);
		HudRuleAccount->OnTractionChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleTractionChanged);
	HudRuleAccount->OnFurnitureChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::ApplyFurnitureState);
	HudRuleAccount->OnShopChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleShopChanged);
	HudRuleAccount->OnQuestsChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::RefreshQuestPanel);
	HudRuleAccount->OnContractsChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::RefreshQuestSlaveList);
	HudRuleAccount->OnSlaveQuestsChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::RefreshSlaveQuestDetails);
	HudRuleAccount->OnShopPurchaseFinished.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleShopPurchaseFinished);
	GetWorldTimerManager().SetTimer(FurnitureRefreshTimer, this, &AMyBondageLifePlayerController::RefreshFurnitureStatePeriodic, 5.0f, true);
	RefreshFurnitureStatePeriodic();
		HudRuleAccount->RefreshTractionState();
	}

	// Restraint status icons (gag / arms / legs / cannot move) live in the HUD too.
	if (!RestraintStatusWidget)
	{
		UClass* StatusClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_RestraintStatus.WBP_RestraintStatus_C"));
		if (!StatusClass)
		{
			StatusClass = UMyBondageLifeRestraintStatusWidget::StaticClass();
		}

		RestraintStatusWidget = CreateWidget<UMyBondageLifeRestraintStatusWidget>(this, StatusClass);
		if (RestraintStatusWidget)
		{
			if (!HostInMainHud(TEXT("W_StatusHost"), RestraintStatusWidget))
			{
				RestraintStatusWidget->AddToViewport(14);
				RestraintStatusWidget->SetPositionInViewport(FVector2D(20.0f, 20.0f), false);
			}
		}
	}
}

void AMyBondageLifePlayerController::SetRestraintMovementBlocked(bool bBlocked)
{
	if (bRestraintMovementBlocked == bBlocked)
	{
		return;
	}

	bRestraintMovementBlocked = bBlocked;

	// Only movement is disabled: the look axes stay untouched so the camera can turn.
	if (bBlocked)
	{
		SetIgnoreMoveInput(true);
	}
	else
	{
		ResetIgnoreMoveInput();
	}
}

void AMyBondageLifePlayerController::PushOutfitsToPawn()
{
	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeAccountSubsystem* Account = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	TArray<int32> Slots;
	TArray<FName> Items;
	for (const TPair<int32, FString>& Pair : Account->GetEquippedOutfits())
	{
		if (Pair.Value.IsEmpty())
		{
			continue;
		}
		Slots.Add(Pair.Key);
		Items.Add(FName(*Pair.Value));
	}

	TArray<FString> Colors;
	for (int32 SlotIndex = 0; SlotIndex < FMyBondageLifeOutfitCatalog::SlotCount; ++SlotIndex)
	{
		const TMap<int32, FString> SlotColors = Account->GetOutfitColors(SlotIndex);
		for (int32 Channel = 1; Channel <= 3; ++Channel)
		{
			const FString* Hex = SlotColors.Find(Channel);
			Colors.Add(Hex ? *Hex : FString());
		}
	}

	if (HasAuthority())
	{
		if (AMyBondageLifeCharacter* TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
		{
			TargetCharacter->SetOutfits(Slots, Items);
			TargetCharacter->SetOutfitColors(Colors);

			TArray<FString> RestraintColors;
			for (int32 SlotIndex = 0; SlotIndex < FMyBondageLifeRestraintCatalog::SlotCount; ++SlotIndex)
			{
				const TMap<int32, FString> SlotColors = Account->GetRestraintColors(SlotIndex);
				for (int32 Channel = 1; Channel <= 3; ++Channel)
				{
					const FString* Hex = SlotColors.Find(Channel);
					RestraintColors.Add(Hex ? *Hex : FString());
				}
			}
			TargetCharacter->SetRestraintColors(RestraintColors);
		}
	}
	else
	{
		ServerSetOutfits(Slots, Items);
		ServerSetOutfitColors(Colors);
	}
}

void AMyBondageLifePlayerController::ServerSetOutfits_Implementation(const TArray<int32>& Slots, const TArray<FName>& Items)
{
	if (AMyBondageLifeCharacter* TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		TargetCharacter->SetOutfits(Slots, Items);
	}
}

void AMyBondageLifePlayerController::HandleOutfitsChanged()
{
	PushOutfitsToPawn();
}

void AMyBondageLifePlayerController::PushHandItemToPawn()
{
	AMyBondageLifeCharacter* TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (!IsLocalPlayerController() || !TargetCharacter)
	{
		return;
	}

	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account || !Account->IsLoggedIn())
	{
		return;
	}

	const FString ItemId = Account->GetHandItem();
	const FName HandItemName = ItemId.IsEmpty() ? NAME_None : FName(*ItemId);
	const bool bChanged = TargetCharacter->GetHandItemId() != HandItemName;
	TargetCharacter->SetHandItem(HandItemName);
	if (!HasAuthority() && bChanged)
	{
		ServerSetHandItem(HandItemName);
	}
}

void AMyBondageLifePlayerController::ServerSetHandItem_Implementation(FName ItemId)
{
	if (AMyBondageLifeCharacter* TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		TargetCharacter->SetHandItem(ItemId);
	}
}

void AMyBondageLifePlayerController::HandleHandItemChanged()
{
	AMyBondageLifeCharacter* OwnCharacter = Cast<AMyBondageLifeCharacter>(GetPawn());
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (OwnCharacter && OwnCharacter->IsArmsRestrained() && Account && !Account->GetHandItem().IsEmpty())
	{
		Account->UnequipHandItem();
		return;
	}
	PushHandItemToPawn();
}

void AMyBondageLifePlayerController::UnequipHandItemForFurnitureInteraction()
{
	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr)
	{
		if (!Account->GetHandItem().IsEmpty())
		{
			Account->UnequipHandItem();
		}
	}
}

void AMyBondageLifePlayerController::PollOtherOutfits()
{
	UGameInstance* GameInstance = GetGameInstance();
	UMyBondageLifeAccountSubsystem* Account = GameInstance
		? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	const FString OwnAccount = Account->GetAccountName();
	for (TActorIterator<AMyBondageLifeCharacter> It(GetWorld()); It; ++It)
	{
		AMyBondageLifeCharacter* Other = *It;
		if (!Other || Other == GetPawn())
		{
			continue;
		}

		const FString OtherAccount = Other->GetAccountName();
		if (OtherAccount.IsEmpty() || OtherAccount.Equals(OwnAccount, ESearchCase::IgnoreCase))
		{
			continue;
		}

		Account->RefreshOutfitsForAccount(OtherAccount);
	}
}

void AMyBondageLifePlayerController::HandleAccountOutfitsChanged(const FString& Account)
{
	if (!HasAuthority())
	{
		return;
	}
	UMyBondageLifeAccountSubsystem* Subsystem = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Subsystem)
	{
		return;
	}

	const TMap<int32, FString> Equipped = Subsystem->GetOutfitsForAccount(Account);

	TArray<int32> Slots;
	TArray<FName> Items;
	for (const TPair<int32, FString>& Pair : Equipped)
	{
		if (Pair.Value.IsEmpty())
		{
			continue;
		}
		Slots.Add(Pair.Key);
		Items.Add(FName(*Pair.Value));
	}

	for (TActorIterator<AMyBondageLifeCharacter> It(GetWorld()); It; ++It)
	{
		AMyBondageLifeCharacter* Other = *It;
		if (Other && Other->GetAccountName().Equals(Account, ESearchCase::IgnoreCase))
		{
			Other->SetOutfits(Slots, Items);
		}
	}
}
void AMyBondageLifePlayerController::ClientReceiveRoomSystemMessage_Implementation(const FString& Message)
{
	ShowSystemChatMessage(Message);
}

void AMyBondageLifePlayerController::ShowSystemChatMessage(const FString& Message)
{
	if (ChatWidget)
	{
		ChatWidget->AddSystemMessage(Message);
	}
	else
	{
		UE_LOG(LogMyBondageLife, Log, TEXT("System chat: %s"), *Message);
	}
}

void AMyBondageLifePlayerController::PushSkinToPawn()
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	const int32 SkinId = Account->GetSkinId();
	if (AMyBondageLifeCharacter* TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		if (HasAuthority())
		{
			TargetCharacter->ServerSetSkin(SkinId);
		}
		else
		{
			TargetCharacter->ServerSetSkin(SkinId);
		}
	}
}

void AMyBondageLifePlayerController::HandleSkinChanged(int32 InSkinId)
{
	PushSkinToPawn();
}
void AMyBondageLifePlayerController::HandleSystemChatMessage(const FString& Text)
{
	// 服务端偶尔会把同一条系统消息推送两次（发送方 + 房间广播），这里去重。
	const double Now = FPlatformTime::Seconds();
	if (Text == LastSystemChatText && Now - LastSystemChatTime < 1.0)
	{
		return;
	}
	LastSystemChatText = Text;
	LastSystemChatTime = Now;
	ShowSystemChatMessage(Text);
}

void AMyBondageLifePlayerController::ServerSetOutfitColors_Implementation(const TArray<FString>& Colors)
{
	if (AMyBondageLifeCharacter* TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		TargetCharacter->SetOutfitColors(Colors);
	}
}
void AMyBondageLifePlayerController::HandleInteractPressed()
{
	const AMyBondageLifeCharacter* SittingPawn = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (SittingPawn)
	{
		TryToggleSitting(SittingPawn->IsSitting() ? nullptr : FindNearbySeat(*SittingPawn));
	}
}

void AMyBondageLifePlayerController::HandleSitKeyPressed()
{
	if (bInFurniture)
	{
		HandleFurnitureInteraction(ActiveFurniture.Get());
		return;
	}
	if (TryOpenRoomLightPanel())
	{
		return;
	}

	if (TryOpenBgmPanel())
	{
		return;
	}

	if (HandleDoorInteraction())
	{
		return;
	}

	AActor* Target = NearbyFurnitureInteractionTarget.Get();
	AMyBondageLifeFurnitureBase* Furniture = Cast<AMyBondageLifeFurnitureBase>(Target);
	if (Furniture)
	{
		HandleFurnitureInteraction(Furniture);
		return;
	}

	if (CanUseSeat())
	{
		TryToggleSitting(Cast<AMyBondageLifeSeatBase>(Target));
	}
}

bool AMyBondageLifePlayerController::CanUseSeat() const
{
	if (bTractionFollower || bKneelApplied || bClimaxLocked)
	{
		return false;
	}

	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	return !Account || !Account->IsRuleEnabled(TEXT("CantSit"));
}

void AMyBondageLifePlayerController::TryToggleSitting(AMyBondageLifeSeatBase* Seat)
{
	AMyBondageLifeCharacter* SittingPawn = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (!SittingPawn)
	{
		return;
	}

	if (SittingPawn->IsSitting())
	{
		SittingPawn->ServerStandUp();
		return;
	}

	if (Seat)
	{
		UnequipHandItemForFurnitureInteraction();
		SittingPawn->ServerSitOnSeat(Seat);
	}
}

AMyBondageLifeSeatBase* AMyBondageLifePlayerController::FindNearbySeat(const AMyBondageLifeCharacter& SittingPawn) const
{
	AMyBondageLifeSeatBase* Best = nullptr;
	double BestDistanceSquared = TNumericLimits<double>::Max();
	const FVector PlayerLocation = SittingPawn.GetActorLocation();
	for (TActorIterator<AMyBondageLifeSeatBase> It(GetWorld()); It; ++It)
	{
		const double ActorDistanceSquared = FVector::DistSquared(PlayerLocation, It->GetActorLocation());
		double PointRangeSquared = AMyBondageLifeSeatBase::InteractionDistanceSquared;
		if (ActorDistanceSquared < BestDistanceSquared && It->FindClosestAvailableSitPoint(SittingPawn, PointRangeSquared))
		{
			Best = *It;
			BestDistanceSquared = ActorDistanceSquared;
		}
	}
	return Best;
}

void AMyBondageLifePlayerController::UpdateSeatHint(bool bShowHint)
{
	if (bShowHint && !SeatHintWidget)
	{
		UClass* HintClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_SitHint.WBP_SitHint_C"));
		if (!HintClass)
		{
			HintClass = UMyBondageLifeSitHintWidget::StaticClass();
		}
		SeatHintWidget = CreateWidget<UMyBondageLifeSitHintWidget>(this, HintClass);
		if (SeatHintWidget)
		{
			SeatHintWidget->AddToViewport(40);
		}
	}

	if (SeatHintWidget)
	{
		SeatHintWidget->SetVisibility(bShowHint
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		SeatHintWidget->SetPositionInViewport(FVector2D(560.0f, 470.0f), false);
	}
}

void AMyBondageLifePlayerController::HandleStandUpOnMove()
{
	AMyBondageLifeCharacter* MovingPawn = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (!MovingPawn || !MovingPawn->IsSitting())
	{
		return;
	}

	MovingPawn->ServerStandUp();
}
void AMyBondageLifePlayerController::ServerSetRestraintColors_Implementation(const TArray<FString>& Colors)
{
	if (AMyBondageLifeCharacter* TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		TargetCharacter->SetRestraintColors(Colors);
	}
}

void AMyBondageLifePlayerController::PushRestraintColors()
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()
		: nullptr;
	if (!Account)
	{
		return;
	}

	TArray<FString> Colors;
	for (int32 SlotIndex = 0; SlotIndex < FMyBondageLifeRestraintCatalog::SlotCount; ++SlotIndex)
	{
		const TMap<int32, FString> SlotColors = Account->GetRestraintColors(SlotIndex);
		for (int32 Channel = 1; Channel <= 3; ++Channel)
		{
			const FString* Hex = SlotColors.Find(Channel);
			Colors.Add(Hex ? *Hex : FString());
		}
	}

	if (AMyBondageLifeCharacter* ColorPawn = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		ColorPawn->SetRestraintColors(Colors);
		if (!HasAuthority())
		{
			ServerSetRestraintColors(Colors);
		}
	}
}

void AMyBondageLifePlayerController::HandleEmoteKeyPressed()
{
	if (bInFurniture) { return; }
	if (bTractionFollower || bKneelApplied) { return; }
	if (bClimaxLocked)
	{
		return;
	}

	const bool bWasOpen = bEmotePanelOpen;
	ToggleEmoteList();
	if (bEmotePanelOpen != bWasOpen)
	{
		PlayUIShortcutClick();
	}
}

void AMyBondageLifePlayerController::ToggleEmoteList()
{
	if (bInFurniture) { return; }
	if (bTractionFollower || bKneelApplied) { return; }
	if (bClimaxLocked)
	{
		return;
	}

	if (!EmoteListWidget)
	{
		UClass* ListClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_EmoteList.WBP_EmoteList_C"));
		if (!ListClass)
		{
			ListClass = UMyBondageLifeEmoteListWidget::StaticClass();
		}

		EmoteListWidget = CreateWidget<UMyBondageLifeEmoteListWidget>(this, ListClass);
		if (!EmoteListWidget)
		{
			return;
		}

		EmoteListWidget->AddToViewport(150);
		EmoteListWidget->OnEmotePicked.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleEmotePicked);
		EmoteListWidget->OnCloseRequested.AddUniqueDynamic(this, &AMyBondageLifePlayerController::CloseEmotePanel);
	}

	if (bEmotePanelOpen)
	{
		CloseEmotePanel();
		return;
	}

	EmoteListWidget->PopulateEmotes();
	EmoteListWidget->SetVisibility(ESlateVisibility::Visible);
		bEmotePanelOpen = true;
		RefreshChatInputState();
}

void AMyBondageLifePlayerController::HandleEmotePicked(FName EmoteId)
{
	const FMyBondageLifeEmoteItem* Item = FMyBondageLifeEmoteCatalog::Find(EmoteId);
	AMyBondageLifeCharacter* EmoteCharacter = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (!Item || !EmoteCharacter)
	{
		return;
	}

	auto Deny = [this](const FString& Reason)
	{
		ShowSystemChatMessage(Reason);
		if (EmoteListWidget)
		{
		CloseEmotePanel();
		}
		SetShowMouseCursor(false);
	};

	// Enum_CharcState：0=Idle，1=Sit(椅子)，2=GroundSit，3=Pet
	int32 StateBit = 0;
	if (EmoteCharacter->IsPetModeActive())
	{
		StateBit = 3;
	}
	else if (EmoteCharacter->IsSitting())
	{
		StateBit = 1;
	}
	if (!FMyBondageLifeEmoteCatalog::MatchesState(*Item, StateBit))
	{
		Deny(TEXT("当前状态无法使用该表情"));
		return;
	}

	// 拘束限制：两个都要满足
	if (EmoteCharacter->GetArmActive() && !Item->bArmBound)
	{
		Deny(TEXT("由于拘束无法发送该表情"));
		return;
	}
	if (EmoteCharacter->GetLegActive() && !Item->bLegBound)
	{
		Deny(TEXT("由于拘束无法发送该表情"));
		return;
	}

	UAnimMontage* Montage = Item->Montage.LoadSynchronous();
	if (!Montage)
	{
		Deny(TEXT("该表情没有配置动画"));
		return;
	}

	EmoteCharacter->PlayEmote(Montage, Item->bIgnoreHeel, Item->PlaySound.ToSoftObjectPath().ToString());

	// 让其他玩家也看到这个表情
	if (!HasAuthority())
	{
		EmoteCharacter->ServerPlayEmote(Item->Montage.ToSoftObjectPath().ToString(), Item->bIgnoreHeel, Item->PlaySound.ToSoftObjectPath().ToString());
	}else
	{
		EmoteCharacter->MulticastPlayEmote(Item->Montage.ToSoftObjectPath().ToString(), Item->bIgnoreHeel, Item->PlaySound.ToSoftObjectPath().ToString());
	}

	// 服务端系统广播，不受口球影响
	if (UMyBondageLifeAccountSubsystem* EmoteAccount = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		EmoteAccount->BroadcastEmote(EmoteId.ToString(), Item->Name);
	}

	if (EmoteListWidget)
	{
		CloseEmotePanel();
	}
	SetShowMouseCursor(false);
	bEmotePanelOpen = false;
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::HandleHudButtonClicked(EMyBondageLifeHudEntryAction Action)
{
	UE_LOG(LogMyBondageLife, Log, TEXT("Hud: clicked action=%d"), static_cast<int32>(Action));

	switch (Action)
	{
	case EMyBondageLifeHudEntryAction::Message:
		ToggleMessageCenter();
		break;
	case EMyBondageLifeHudEntryAction::FriendList:
		ToggleFriendList();
		break;
	case EMyBondageLifeHudEntryAction::Wardrobe:
		ToggleWardrobe();
		break;
	case EMyBondageLifeHudEntryAction::Quest:
		ToggleQuest();
		break;

	case EMyBondageLifeHudEntryAction::Shop:
		ToggleShop();
		break;

	case EMyBondageLifeHudEntryAction::Emote:
		ToggleEmoteList();
		break;
	case EMyBondageLifeHudEntryAction::Remote:
		ToggleRemote();
		break;
	default:
		TogglePlayerInfo();
		break;
	}
}

void AMyBondageLifePlayerController::CloseEmotePanel()
{
	if (EmoteListWidget)
	{
		EmoteListWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	bEmotePanelOpen = false;
	SetShowMouseCursor(false);

	// 面板可能加过移动/视角忽略，这里全部清干净，避免关闭后无法操作。
	SetIgnoreMoveInput(false);
	ResetIgnoreMoveInput();
	ResetIgnoreLookInput();
	SetInputMode(FInputModeGameOnly());
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::ToggleRemote()
{
	if (bInFurniture) { return; }
	if (bTractionFollower || bKneelApplied) { return; }
	if (bClimaxLocked)
	{
		return;
	}

	if (!RemoteWidget)
	{
		UClass* RemoteClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_Remote.WBP_Remote_C"));
		if (!RemoteClass || !RemoteClass->IsChildOf(UMyBondageLifeRemoteWidget::StaticClass()))
		{
			RemoteClass = UMyBondageLifeRemoteWidget::StaticClass();
		}

		RemoteWidget = CreateWidget<UMyBondageLifeRemoteWidget>(this, RemoteClass);
		if (!RemoteWidget)
		{
			return;
		}
		RemoteWidget->OnCloseRequested.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleRemotePanelClosed);
		RemoteWidget->SetVisibility(ESlateVisibility::Collapsed);
		RemoteWidget->AddToViewport(150);
	}

	if (bRemotePanelOpen)
	{
		CloseRemotePanel();
		return;
	}

	RemoteWidget->SetVisibility(ESlateVisibility::Visible);
	RemoteWidget->OpenPanel();
	bRemotePanelOpen = true;
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::HandleRemoteKeyPressed()
{
	if (bChatTextInput || IsGameMenuOpen())
	{
		return;
	}

	const bool bWasOpen = bRemotePanelOpen;
	ToggleRemote();
	if (bRemotePanelOpen != bWasOpen)
	{
		PlayUIShortcutClick();
	}
}

void AMyBondageLifePlayerController::HandleRemotePanelClosed()
{
	if (bRemotePanelOpen)
	{
		CloseRemotePanel();
	}
}

void AMyBondageLifePlayerController::CloseRemotePanel()
{
	if (RemoteWidget)
	{
		RemoteWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	bRemotePanelOpen = false;
	SetShowMouseCursor(false);

	// 面板可能加过移动/视角忽略，这里全部清干净，避免关闭后无法操作。
	SetIgnoreMoveInput(false);
	ResetIgnoreMoveInput();
	ResetIgnoreLookInput();
	SetInputMode(FInputModeGameOnly());
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::ToggleRulePanelFor(const FString& TargetAccount)
{
	// 已经打开时只刷新内容，不再关闭（防止按钮触发两次导致一开一合）。
	if (bRulePanelOpen && RulePanelWidget)
	{
		bRuleDetailOpen = false;
	RuleTargetAccount = TargetAccount;
		RulePanelWidget->SetVisibility(ESlateVisibility::Visible);
		RulePanelWidget->PopulateRules(TargetAccount);
		return;
	}

	UMyBondageLifeAccountSubsystem* RuleAccount = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!RuleAccount)
	{
		return;
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Rule: open requested for target='%s'"), *TargetAccount);

	// 先拉「被查看者」的规则，确认对方有主人且有权限，再开面板。
	TWeakObjectPtr<AMyBondageLifePlayerController> WeakThis(this);
	RuleAccount->RefreshRulesFor(TargetAccount, [WeakThis, TargetAccount](bool bOk)
	{
		AMyBondageLifePlayerController* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}

		UMyBondageLifeAccountSubsystem* Account = Self->GetGameInstance()
			? Self->GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
		if (!bOk || !Account || !Account->HasMasterAccount())
		{
			Self->ShowSystemChatMessage(TEXT("\u5BF9\u65B9\u6CA1\u6709\u4E3B\u4EBA\uFF0C\u65E0\u6CD5\u67E5\u770B\u5974\u96B6\u89C4\u5219"));
			return;
		}

		Self->OpenRulePanelNow(TargetAccount);
	});
}

void AMyBondageLifePlayerController::OpenRulePanelNow(const FString& TargetAccount)
{
	if (!RulePanelWidget)
	{
		UClass* PanelClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_RulePanel.WBP_RulePanel_C"));
		if (!PanelClass)
		{
			PanelClass = UMyBondageLifeRulePanelWidget::StaticClass();
		}

		RulePanelWidget = CreateWidget<UMyBondageLifeRulePanelWidget>(this, PanelClass);
		if (!RulePanelWidget)
		{
			return;
		}

		RulePanelWidget->AddToViewport(600);

		if (RulePanelWidget->WidgetTree && RulePanelWidget->WidgetTree->RootWidget)
		{
			RulePanelWidget->WidgetTree->RootWidget->SetVisibility(ESlateVisibility::Visible);
			UE_LOG(LogMyBondageLife, Log, TEXT("Rule: root widget %s forced visible"), *RulePanelWidget->WidgetTree->RootWidget->GetName());
		}
		RulePanelWidget->SetIsFocusable(true);

		RulePanelWidget->OnSwitchRequested.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleRuleSwitchRequested);
		RulePanelWidget->OnDetailRequested.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleRuleDetailRequested);
		RulePanelWidget->OnClosed.AddUniqueDynamic(this, &AMyBondageLifePlayerController::CloseRulePanel);

		// 规则数据回来（或保存回包）后，刷新面板里的行。
		if (UMyBondageLifeAccountSubsystem* Sub = GetGameInstance()
			? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
		{
			Sub->OnRulesChanged.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleRulesCacheChanged);
		}
	}

	bRuleDetailOpen = false;
	RuleTargetAccount = TargetAccount;
	RulePanelWidget->SetVisibility(ESlateVisibility::Visible);
	RulePanelWidget->PopulateRules(TargetAccount);

	UE_LOG(LogMyBondageLife, Log, TEXT("Rule: panel vis=%d inViewport=%d"), static_cast<int32>(RulePanelWidget->GetVisibility()), RulePanelWidget->IsInViewport() ? 1 : 0);

	bRulePanelOpen = true;
	SetShowMouseCursor(true);

	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(RulePanelWidget->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
}

void AMyBondageLifePlayerController::CloseRulePanel()
{
	if (RulePanelWidget)
	{
		RulePanelWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	bRulePanelOpen = false;
	SetShowMouseCursor(false);
	SetInputMode(FInputModeGameOnly());
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::HandleRuleSwitchRequested(const FString& RuleId, bool bWantEnabled)
{
	UE_LOG(LogMyBondageLife, Log, TEXT("Rule: switch request rule='%s' -> %d target='%s'"), *RuleId, bWantEnabled ? 1 : 0, *RuleTargetAccount);
	if (UMyBondageLifeAccountSubsystem* RuleAccount = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		// 改的是「被查看者」的规则（RuleTargetAccount），不是自己。
		RuleAccount->SetRule(RuleTargetAccount, RuleId, bWantEnabled, FString());
	}else
	{
		ShowSystemChatMessage(TEXT("\u65E0\u6743\u4FEE\u6539\u8BE5\u89C4\u5219"));
	}

	if (RulePanelWidget)
	{
		RulePanelWidget->PopulateRules(RuleTargetAccount);
	}
}

// HandleRuleDetailRequested is defined below.

void AMyBondageLifePlayerController::HandleRulesCacheChanged()
{
	if (bRulePanelOpen && RulePanelWidget)
	{
		RulePanelWidget->PopulateRules(RuleTargetAccount);
	}
}

void AMyBondageLifePlayerController::HandleRuleDetailRequested(const FString& RuleId)
{
	UE_LOG(LogMyBondageLife, Log, TEXT("RuleDetail: request '%s' target='%s'"), *RuleId, *RuleTargetAccount);
	if (!RuleDetailWidget)
	{
		UClass* PanelClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_RuleDetail.WBP_RuleDetail_C"));
		if (!PanelClass)
		{
			PanelClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_RuleDetailPanel.WBP_RuleDetailPanel_C"));
		}
		if (!PanelClass)
		{
			PanelClass = UMyBondageLifeRuleDetailPanelWidget::StaticClass();
		}

		RuleDetailWidget = CreateWidget<UMyBondageLifeRuleDetailPanelWidget>(this, PanelClass);
		if (!RuleDetailWidget)
		{
			UE_LOG(LogMyBondageLife, Warning, TEXT("RuleDetail: CreateWidget failed (class=%s)"), PanelClass ? *PanelClass->GetName() : TEXT("none"));
			return;
		}

		RuleDetailWidget->AddToViewport(700);

	UE_LOG(LogMyBondageLife, Log, TEXT("RuleDetail: created %s"), *PanelClass->GetName());
		RuleDetailWidget->OnSaved.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleRuleDetailSaved);
		RuleDetailWidget->OnClosed.AddUniqueDynamic(this, &AMyBondageLifePlayerController::CloseRuleDetailPanel);
	}

	RuleDetailWidget->SetVisibility(ESlateVisibility::Visible);
	RuleDetailWidget->BuildForRule(RuleId);
	bRuleDetailOpen = true;
	RefreshChatInputState();

	SetShowMouseCursor(true);
	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(RuleDetailWidget->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
}

void AMyBondageLifePlayerController::HandleRuleDetailSaved(const FString& RuleId, const FMyBondageLifeRuleDetail& Detail)
{
	if (UMyBondageLifeAccountSubsystem* RuleAccount = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		RuleAccount->SetRuleDetail(RuleTargetAccount, RuleId, Detail);
	}

	CloseRuleDetailPanel();
}

void AMyBondageLifePlayerController::CloseRuleDetailPanel()
{
	if (RuleDetailWidget)
	{
		RuleDetailWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
	bRuleDetailOpen = false;
	SetShowMouseCursor(bRulePanelOpen);
	RefreshChatInputState();
}

bool AMyBondageLifePlayerController::HandleEscapePanels()
{
	if (RoomLightPanel.IsValid())
	{
		CloseRoomLightPanel();
		return true;
	}

	// 高潮期间忽略所有快捷键（含 ESC）。
	if (bClimaxLocked)
	{
		return true;
	}

	if (bRemotePanelOpen)
	{
		CloseRemotePanel();
		return true;
	}

	if (TicketConfirmDialog)
	{
		CloseTicketConfirmation();
		return true;
	}

	if (bShopOpen)
	{
		CloseShop();
		return true;
	}

	// 添加/切换任务面板优先关闭，不影响下一层。
	if (AddQuestPanelWidget && AddQuestPanelWidget->GetVisibility() == ESlateVisibility::Visible)
	{
		AddQuestPanelWidget->SetVisibility(ESlateVisibility::Collapsed);
		return true;
	}

	// 任务面板。
	if (bQuestOpen)
	{
		CloseQuest();
		return true;
	}

	// 游戏设置最优先关闭。
	if (SettingsWidget && SettingsWidget->IsPanelOpen())
	{
		SettingsWidget->ClosePanel();
		return true;
	}

	// 细节面板优先关闭，其次规则面板。
	if (bRuleDetailOpen)
	{
		CloseRuleDetailPanel();
		return true;
	}

	if (bRulePanelOpen)
	{
		CloseRulePanel();
		return true;
	}

	// 衣柜里的弹层（锁输入 / 锁菜单 / 颜色 / 拘束选择 / 衣服选择）优先于衣柜本体。
	if (WardrobeWidget && WardrobeWidget->CloseTopPopup())
	{
		return true;
	}

	// 表情动作面板。
	if (bEmotePanelOpen)
	{
		CloseEmotePanel();
		return true;
	}

	// 消息通知。
	if (MessageCenterWidget && MessageCenterWidget->IsPanelOpen())
	{
		MessageCenterWidget->CloseCenter();
		return true;
	}
	return false;
}


void AMyBondageLifePlayerController::HandleRomanceFailed(const FString& Code, const FString& Message)
{
	FString Toast;
	if (Code == TEXT("SELF_LIMIT_REACHED"))
	{
		Toast = TEXT("自己已经有了5位恋人");
	}
	else if (Code == TEXT("TARGET_LIMIT_REACHED"))
	{
		Toast = TEXT("对方已经有了5位恋人");
	}
	else if (Code == TEXT("TOO_EARLY"))
	{
		Toast = TEXT("成为恋人满7天后才能结婚");
	}
	else
	{
		return;
	}

	if (MainHudWidget)
	{
		if (UFunction* BoardCastFunction = MainHudWidget->FindFunction(TEXT("CreateBoardCastText")))
		{
			struct FBoardCastParams
			{
				FText Text;
			};

			FBoardCastParams Params;
			Params.Text = FText::FromString(Toast);
			MainHudWidget->ProcessEvent(BoardCastFunction, &Params);
		}
	}
}
// ---------------------------------------------------------------------------
// 性欲值 / 高潮（纯客户端计算）
// ---------------------------------------------------------------------------

float AMyBondageLifePlayerController::ComputeLibidoSum() const
{
	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account)
	{
		return 0.0f;
	}

	float Sum = 0.0f;
	for (int32 SlotIndex = 0; SlotIndex < FMyBondageLifeRestraintCatalog::SlotCount; ++SlotIndex)
	{
		const FString ItemId = Account->GetEquippedRestraint(SlotIndex);
		if (ItemId.IsEmpty())
		{
			continue;
		}

		if (const FMyBondageLifeRestraintItem* Item = FMyBondageLifeRestraintCatalog::Find(FName(*ItemId)))
		{
			if (Account->GetEquippedRestraintIsOn(SlotIndex))
			{
				Sum += Item->GetLibidoForGear(Account->GetEquippedRestraintGear(SlotIndex));
			}
		}
	}
	if (bInFurniture && ActiveFurniture.IsValid())
	{
		Sum += ActiveFurniture->GetLibido();
	}

	return Sum;
}

void AMyBondageLifePlayerController::TickSexLibido()
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account)
	{
		return;
	}

	// 高潮 5 秒内冻结性欲值，等表现结束再清零。
	if (bClimaxLocked)
	{
		return;
	}

	// 高潮控制档位：0=禁止 1=允许 2=轻微 3=猛烈 4=寸止
	static const float OrgasmCaps[] = { 0.0f, 100.0f, 40.0f, 70.0f, 99.0f };
	const int32 OrgasmLevel = FMath::Clamp(Account->GetOrgasmControl(), 0, 4);
	const float OrgasmCap = OrgasmCaps[OrgasmLevel];

	if (MainHudWidget)
	{
		MainHudWidget->SetSexBanProgress((100.0f - OrgasmCap) / 100.0f);
	}

	if (OrgasmCap <= 0.0f)
	{
		// 禁止：不增长，并清空已有进度。
		if (SexValue != 0.0f)
		{
			SexValue = 0.0f;
			if (MainHudWidget)
			{
				MainHudWidget->SetSexProgress(0.0f, 0.0f, false);
			}
			UpdateLibidoEffects(0.0f);
		}
		return;
	}

	const float Sum = ComputeLibidoSum();
	if (Sum <= 0.0f)
	{
		// 没有带 Libido 的拘束：每 3 秒衰减 1.5%，直到 0。
		if (SexValue > 0.0f)
		{
			SexValue = FMath::Clamp(SexValue - 1.5f, 0.0f, OrgasmCap);
			if (MainHudWidget)
			{
				MainHudWidget->SetSexProgress(SexValue / 100.0f, SexValue, false);
			}
			UpdateLibidoEffects(SexValue);
		}
		return;
	}

	SexValue = FMath::Min(SexValue + Sum, OrgasmCap);
	if (OrgasmCap >= 100.0f && SexValue >= 100.0f)
	{
		// 先停在满值（界面显示 100%），5 秒高潮结束后再清零。
		SexValue = 100.0f;
		OnOrgasmReached();
		BeginClimaxSequence();

		// 全房间可见的公开文本。
		const FString Name = Account->GetCharacterName().IsEmpty() ? TEXT("有人") : Account->GetCharacterName();
		Account->BroadcastSystemText(FString::Printf(TEXT("%s兴奋值满了！"), *Name), FString());
	}

	if (MainHudWidget)
	{
		MainHudWidget->SetSexProgress(SexValue / 100.0f, SexValue, true);
	}

	UpdateLibidoEffects(SexValue);

	{
	}
}
void AMyBondageLifePlayerController::UpdateLibidoEffects(float Value)
{
	const int32 Level = (Value >= 70.0f) ? 2 : ((Value >= 40.0f) ? 1 : 0);
	if (AMyBondageLifeCharacter* LibidoCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		LibidoCharacter->SetLibidoScreenLevel(Level);
		LibidoCharacter->SetLibidoGasping(Level >= 1);
	}
	if (Level == LibidoEffectLevel)
	{
		return;
	}
	LibidoEffectLevel = Level;
	if (Level >= 2)
	{
		GetWorldTimerManager().SetTimer(LibidoShakeTimer, this,
			&AMyBondageLifePlayerController::PlayLibidoShake, 3.0f, true);
	}
	else
	{
		GetWorldTimerManager().ClearTimer(LibidoShakeTimer);
	}

	if (UWorld* AudioWorld = GetWorld())
	{
		if (Level >= 1)
		{
			AudioWorld->GetTimerManager().SetTimer(LibidoAudioTimer, this,
				&AMyBondageLifePlayerController::TickLibidoAudio, 0.35f, true);
		}
		else
		{
			AudioWorld->GetTimerManager().ClearTimer(LibidoAudioTimer);
		}
	}

	// Heartbeat is a local effect. Breathing is replicated by the character.
	auto EnsureAudio = [this](TObjectPtr<UAudioComponent>& Comp, const TCHAR* Path, bool bPlay)
	{
		if (bPlay)
		{
			if (!Comp)
			{
				Comp = NewObject<UAudioComponent>(this);
				Comp->bAutoDestroy = false;
				Comp->bIsUISound = true;
				Comp->bAllowSpatialization = false;
				Comp->RegisterComponent();
			}
			if (!Comp->Sound)
			{
				Comp->SetSound(LoadObject<USoundBase>(nullptr, Path));
			}
			if (Comp->Sound && !Comp->IsPlaying())
			{
				Comp->Play();
			}
		}
		else if (Comp && Comp->IsPlaying())
		{
			Comp->Stop();
		}
	};

	EnsureAudio(HeartbeatAudio, TEXT("/Game/Characters/Sound/Sex/Sound_Heartbeat_Cue.Sound_Heartbeat_Cue"), Level >= 1);
}

void AMyBondageLifePlayerController::PlayLibidoShake()
{
	if (PlayerCameraManager && IsLocalPlayerController() && GetPawn() && LibidoEffectLevel >= 2)
	{
		PlayerCameraManager->StartCameraShake(UMyBondageLifeLibidoShake::StaticClass());
	}
}

void AMyBondageLifePlayerController::TickLibidoAudio()
{
	auto KeepPlaying = [](TObjectPtr<UAudioComponent>& Comp)
	{
		if (Comp && Comp->Sound && !Comp->IsPlaying())
		{
			Comp->Play();
		}
	};

	if (LibidoEffectLevel >= 1)
	{
		KeepPlaying(HeartbeatAudio);
	}
}
void AMyBondageLifePlayerController::BeginClimaxSequence()
{
	if (bClimaxLocked)
	{
		return;
	}
	bClimaxLocked = true;

	if (AMyBondageLifeCharacter* ClimaxCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		ClimaxCharacter->BeginClimax();
	}

	DisableInput(this);
	// 只锁移动，保留鼠标旋转视角；同时让角色 Move() 直接返回，防止 EnhancedInput 绕过忽略标记。
	SetIgnoreMoveInput(true);
	if (AMyBondageLifeCharacter* ClimaxPawn = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		ClimaxPawn->bBlockMoveInput = true;
	}

	// 临时隐藏 HUD / 聊天。
	ClimaxHiddenHud = MainHudWidget;
	if (ClimaxHiddenHud)
	{
		ClimaxSavedHudVisibility = ClimaxHiddenHud->GetVisibility();
		ClimaxHiddenHud->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (ChatWidget)
	{
		ChatWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (UWorld* ClimaxWorld = GetWorld())
	{
		ClimaxWorld->GetTimerManager().SetTimer(ClimaxTimer, this,
			&AMyBondageLifePlayerController::EndClimaxSequence, 10.0f, false);
	}
}

void AMyBondageLifePlayerController::EndClimaxSequence()
{
	bClimaxLocked = false;

	// 5 秒高潮结束：性欲值此时才清零，并同步界面与阈值效果。
	SexValue = 0.0f;
	if (MainHudWidget)
	{
		MainHudWidget->SetSexProgress(0.0f, 0.0f, false);
	}
	UpdateLibidoEffects(0.0f);

	if (AMyBondageLifeCharacter* ClimaxCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		ClimaxCharacter->EndClimax();
	}

	EnableInput(this);
	SetIgnoreMoveInput(false);
	if (AMyBondageLifeCharacter* ClimaxPawn = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		ClimaxPawn->bBlockMoveInput = false;
	}

	if (ClimaxHiddenHud)
	{
		ClimaxHiddenHud->SetVisibility(ClimaxSavedHudVisibility);
		ClimaxHiddenHud = nullptr;
	}
	if (ChatWidget)
	{
		ChatWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
}

void AMyBondageLifePlayerController::ToggleSettings()
{
	if (bInFurniture) { return; }
	if (bTractionFollower || bKneelApplied) { return; }
	if (bClimaxLocked)
	{
		return;
	}

	if (!SettingsWidget)
	{
		SettingsWidget = UMyBondageLifeSettingsWidget::CreatePanel(this);
		if (SettingsWidget)
		{
			SettingsWidget->AddToViewport(600);
		}
	}

	if (!SettingsWidget)
	{
		return;
	}

	SettingsWidget->TogglePanel();
}

void AMyBondageLifePlayerController::StartBondageWear(int32 SlotIndex, FName ItemId, AMyBondageLifeCharacter* Target, float Duration, bool bSelfTarget, const FString& TargetAccount)
{
	AMyBondageLifeCharacter* Binder = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (!Binder || !Target)
	{
		return;
	}

	Binder->ServerStartBondage(Target, Duration, bSelfTarget, SlotIndex, ItemId, TargetAccount);
}

void AMyBondageLifePlayerController::ClientBondageStarted(float Duration, int32 InRole, int32 SlotIndex, FName ItemId, const FString& BinderName, const FString& TargetName, const FString& TargetAccount)
{
	UE_LOG(LogMyBondageLife, Log, TEXT("Bondage: ClientBondageStarted dur=%.2f role=%d"), Duration, InRole);

	bBondageUiActive = true;
	BondageDuration = FMath::Max(0.1f, Duration);
	BondageElapsed = 0.0f;
	bBondageSelfTarget = (InRole == 2);
	bBondageBinder = (InRole != 1);
	if (bBondageBinder)
	{
		HideWardrobeForBondage();
	}
	BondagePendingSlot = SlotIndex;
	BondagePendingItem = ItemId;
	BondageBinderName = BinderName;
	BondageTargetName = TargetName;
	BondageTargetAccount = TargetAccount;

	SetIgnoreMoveInput(true);

	// 彻底禁止移动（EnhancedInput 的移动不受 SetIgnoreMoveInput 影响）。
	if (ACharacter* BondagePawn = Cast<ACharacter>(GetPawn()))
	{
		if (UCharacterMovementComponent* Movement = BondagePawn->GetCharacterMovement())
		{
			Movement->DisableMovement();
		}
	}

	const FString Label = (InRole == 1) ? TEXT("受缚中（按Space抵抗）") : TEXT("捆绑中（按Space取消）");
	if (MainHudWidget)
	{
		MainHudWidget->ShowBondageProgress(0.0f, Label);
	}

	GetWorldTimerManager().SetTimer(BondageProgressTimer, [this, Label]()
	{
		BondageElapsed += 0.05f;
		const float Alpha = FMath::Clamp(BondageElapsed / BondageDuration, 0.0f, 1.0f);
		if (MainHudWidget)
		{
			MainHudWidget->ShowBondageProgress(Alpha, Label);
		}

		if (Alpha >= 1.0f)
		{
			GetWorldTimerManager().ClearTimer(BondageProgressTimer);
		}
	}, 0.05f, true);
}

void AMyBondageLifePlayerController::ClientBondageEnded(bool bSuccess, bool bResisted, const FString& BinderName, const FString& TargetName, const FString& TargetAccount)
{
	if (!bBondageUiActive)
	{
		return;
	}

	bBondageUiActive = false;
	GetWorldTimerManager().ClearTimer(BondageProgressTimer);
	SetIgnoreMoveInput(false);

	if (ACharacter* BondagePawn = Cast<ACharacter>(GetPawn()))
	{
		if (UCharacterMovementComponent* Movement = BondagePawn->GetCharacterMovement())
		{
			Movement->SetMovementMode(MOVE_Walking);
	}
	}

	if (MainHudWidget)
	{
		MainHudWidget->HideBondageProgress();
	}

	if (bBondageBinder)
	{
		RestoreWardrobeAfterBondage();
	}

	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account)
	{
		return;
	}

	if (bSuccess)
	{
		// 只有拘束者客户端负责落地穿戴，避免双方各穿一次。
		if (!bBondageBinder)
		{
			return;
		}

		UE_LOG(LogMyBondageLife, Log, TEXT("Bondage: equip targetAccount=[%s] own=[%s] slot=%d item=%s"),
			*BondageTargetAccount, *Account->GetAccountName(), BondagePendingSlot, *BondagePendingItem.ToString());

		if (BondagePendingSlot >= 0 && !BondagePendingItem.IsNone())
		{
			if (BondageTargetAccount.IsEmpty() || BondageTargetAccount.Equals(Account->GetAccountName(), ESearchCase::IgnoreCase))
			{
				Account->EquipRestraint(BondagePendingSlot, BondagePendingItem.ToString());
			}
			else
			{
				Account->EquipRestraintFor(BondageTargetAccount, BondagePendingSlot, BondagePendingItem.ToString());
			}
		}
	}
	else
	{
		// 只有发起方负责发公开文本，避免重复。
		if (bBondageBinder)
		{
			Account->BroadcastSystemText(
				bResisted
					? FString::Printf(TEXT("%s抵抗了%s的拘束"), *TargetName, *BinderName)
					: FString::Printf(TEXT("%s取消了对%s的拘束"), *BinderName, *TargetName),
				FString());
		}
	}
}

void AMyBondageLifePlayerController::CancelBondage()
{
	if (!bBondageUiActive)
	{
		return;
	}

	if (AMyBondageLifeCharacter* BondageChar = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		BondageChar->ServerCancelBondage();
	}
}

FString AMyBondageLifePlayerController::GetOwnAccountName() const
{
	if (const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		return Account->GetAccountName();
	}
	return FString();
}

void AMyBondageLifePlayerController::HideWardrobeForBondage()
{
	if (WardrobeWidget)
	{
		WardrobeWidget->SetPanelHiddenForBondage(true);
	}
}

void AMyBondageLifePlayerController::RestoreWardrobeAfterBondage()
{
	if (WardrobeWidget)
	{
		WardrobeWidget->SetPanelHiddenForBondage(false);
	}
}

void AMyBondageLifePlayerController::ServerAssignAccount_Implementation(const FString& InAccount)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	if (InAccount.IsEmpty())
	{
		return;
	}

	if (PlayerState)
	{
		PlayerState->SetPlayerName(InAccount);
	}
	if (AMyBondageLifeCharacter* AssignedCharacter = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		AssignedCharacter->SetAccountNameFree(InAccount);
	}
}


void AMyBondageLifePlayerController::ApplyUIFontsPass()
{
	auto ApplyTo = [](UUserWidget* Widget)
	{
		if (Widget)
		{
			MyBondageLifeUI::ApplyFonts(Widget);
		}
	};

	ApplyTo(MainHudWidget);
	ApplyTo(ChatWidget);
	ApplyTo(WardrobeWidget);
	ApplyTo(PlayerInfoWidget);
	ApplyTo(FriendListWidget);
	ApplyTo(MessageCenterWidget);
	ApplyTo(LoginWidget);
	ApplyTo(GameMenuWidget);
	ApplyTo(HostInfoWidget);
	ApplyTo(RulePanelWidget);
	ApplyTo(EmoteListWidget);
	ApplyTo(SeatHintWidget);

	++UIFontPassCount;
}

void AMyBondageLifePlayerController::ToggleTractionFor(const FString& TargetAccount)
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account || TargetAccount.IsEmpty())
	{
		return;
	}

	const FString MyName = Account->GetCharacterName();

	// 聊天用角色名（不是账号）：在房间里找目标角色。
	FString TargetName = TargetAccount;
	if (GetWorld())
	{
		for (TActorIterator<AMyBondageLifeCharacter> It(GetWorld()); It; ++It)
		{
			if (IsValid(*It) && (*It)->GetAccountName().Equals(TargetAccount, ESearchCase::IgnoreCase))
			{
				const FString FoundName = (*It)->GetCharacterName().ToString();
				if (!FoundName.IsEmpty())
				{
					TargetName = FoundName;
				}
				break;
			}
		}
	}

	const bool bAlready = Account->HasTractionFollower(TargetAccount);

	// 聊天只由发起方广播一次，用角色名。
	auto BroadcastOnce = [Account](const FString& Text)
	{
		Account->BroadcastSystemText(Text, FString());
	};

	if (bAlready)
	{
		Account->StopTraction(TargetAccount);
		BroadcastOnce(FString::Printf(TEXT("%s结束了对%s的牵引。"), *MyName, *TargetName));
	}
	else
	{
		Account->StartTraction(TargetAccount, [BroadcastOnce, MyName, TargetName]()
		{
			BroadcastOnce(FString::Printf(TEXT("%s开始了对%s的牵引。"), *MyName, *TargetName));
		});
	}
}

void AMyBondageLifePlayerController::HandleTractionChanged()
{
	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account)
	{
		return;
	}

	TractionLeaderAccount = Account->GetTractionLeader();
	bTractionFollower = !TractionLeaderAccount.IsEmpty();

	// 找房间内的牵引者角色。
	TractionLeaderActor = nullptr;
	if (bTractionFollower && GetWorld())
	{
		for (TActorIterator<AMyBondageLifeCharacter> It(GetWorld()); It; ++It)
		{
			AMyBondageLifeCharacter* Candidate = *It;
			if (Candidate && Candidate->GetAccountName().Equals(TractionLeaderAccount, ESearchCase::IgnoreCase))
			{
				TractionLeaderActor = Candidate;
				break;
			}
		}
	}


	// 注意：SetIgnoreMoveInput 会让 AddMovementInput 也被忽略，牵引跟随不能使用它；
	// 玩家输入由角色上的 bBlockMoveInput 屏蔽，跟随输入仍然生效。
	if (bTractionFollower)
	{
		ResetIgnoreMoveInput();
	}

	if (!bTractionFollower && FollowerOriginalWalkSpeed >= 0.0f)
	{
		if (ACharacter* RestoreChar = Cast<ACharacter>(GetPawn()))
		{
			if (UCharacterMovementComponent* RestoreMove = RestoreChar->GetCharacterMovement())
			{
				RestoreMove->MaxWalkSpeed = FollowerOriginalWalkSpeed;
			}
		}
		FollowerOriginalWalkSpeed = -1.0f;
	}

	if (AMyBondageLifeCharacter* Controlled = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		Controlled->bBlockMoveInput = bTractionFollower;
	}


	if (MainHudWidget)
	{
		MainHudWidget->SetTractionOverlayVisible(bTractionFollower);
	}
}

void AMyBondageLifePlayerController::UpdateTractionFollow(float DeltaTime)
{
	if (bTractionFollower && !TractionLeaderActor.IsValid())
	{
		// 事件到达时对方角色可能还没复制到本端，短时间内重试解析。
		TractionLeaderRetrySeconds -= DeltaTime;
		if (TractionLeaderRetrySeconds <= 0.0f)
		{
			TractionLeaderRetrySeconds = 0.2f;
			HandleTractionChanged();
		}
		return;
	}

	if (!bTractionFollower || !TractionLeaderActor.IsValid())
	{
		return;
	}

	AMyBondageLifeCharacter* Follower = Cast<AMyBondageLifeCharacter>(GetPawn());
	AMyBondageLifeCharacter* Leader = TractionLeaderActor.Get();
	if (!Follower || !Leader || Follower == Leader)
	{
		return;
	}

	UCharacterMovementComponent* MoveComp = Follower->GetCharacterMovement();
	if (!MoveComp)
	{
		return;
	}

	// 跟随速度只使用跟随者自己的移动速度：客户端与服务器必须一致，
	// 否则服务器会按服务端的 MaxWalkSpeed 纠正客户端预测，表现为走一步被拉回。
	if (FollowerOriginalWalkSpeed < 0.0f)
	{
		FollowerOriginalWalkSpeed = MoveComp->MaxWalkSpeed;
	}
	MoveComp->MaxWalkSpeed = FollowerOriginalWalkSpeed;

	const float LeaderSpeed = Leader->GetVelocity().Size2D();
	const float Distance = FVector::Dist(Follower->GetActorLocation(), Leader->GetActorLocation());
	const bool bLeaderMoving = LeaderSpeed > 10.0f;
	if (Distance > 40.0f && (bLeaderMoving || Distance > 120.0f))
	{
		const FVector Direction = (Leader->GetActorLocation() - Follower->GetActorLocation()).GetSafeNormal2D();
		Follower->AddMovementInput(Direction, 1.0f);
		Follower->SetActorRotation(FRotator(0.0f, Direction.Rotation().Yaw, 0.0f));
	}

}

void AMyBondageLifePlayerController::UpdateTractionChains(float DeltaTime)
{
	if (!IsLocalPlayerController() || !GetWorld())
	{
		return;
	}

	AMyBondageLifeCharacter* Local = Cast<AMyBondageLifeCharacter>(GetPawn());
	const UGameInstance* GameInstance = GetGameInstance();
	const auto* Account = GameInstance ? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	const FString LeaderAccount = Account && Account->IsLoggedIn() ? Account->GetTractionLeader() : FString();
	if (Local && (ReportedTractionPawn.Get() != Local || ReportedTractionLeader != LeaderAccount))
	{
		Local->ServerSetTractionLeaderAccount(LeaderAccount);
		ReportedTractionPawn = Local;
		ReportedTractionLeader = LeaderAccount;
	}

	TractionVisualRefreshSeconds -= DeltaTime;
	if (TractionVisualRefreshSeconds > 0.0f)
	{
		return;
	}
	TractionVisualRefreshSeconds = 0.1f;

	TMap<FName, AMyBondageLifeCharacter*> Characters;
	for (TActorIterator<AMyBondageLifeCharacter> It(GetWorld()); It; ++It)
	{
		if (IsValid(*It) && !It->GetAccountName().IsEmpty())
		{
			Characters.Add(FName(*It->GetAccountName()), *It);
		}
	}

	TMap<TWeakObjectPtr<AMyBondageLifeCharacter>, AMyBondageLifeCharacter*> Desired;
	for (const auto& Entry : Characters)
	{
		AMyBondageLifeCharacter* Follower = Entry.Value;
		const FString& LeaderName = Follower == Local ? LeaderAccount : Follower->GetTractionLeaderAccount();
		AMyBondageLifeCharacter* Leader = Characters.FindRef(FName(*LeaderName));
		if (Leader && Leader != Follower)
		{
			Desired.Add(Follower, Leader);
		}
	}
	for (auto It = TractionCables.CreateIterator(); It; ++It)
	{
		const FTractionCable& Cable = It.Value();
		if (!Cable.Actor.IsValid() || !Cable.Leader.IsValid() || Desired.FindRef(It.Key()) != Cable.Leader.Get())
		{
			if (AActor* Actor = Cable.Actor.Get())
			{
				Actor->Destroy();
			}
			It.RemoveCurrent();
		}
	}

	if (!ChainCableClass)
	{
		return;
	}
	for (const auto& Entry : Desired)
	{
		AMyBondageLifeCharacter* Follower = Entry.Key.Get();
		AMyBondageLifeCharacter* Leader = Entry.Value;
		if (!Follower || TractionCables.Contains(Entry.Key))
		{
			continue;
		}

		const FTransform SpawnTransform(Leader->GetActorLocation());
		AActor* Actor = GetWorld()->SpawnActorDeferred<AActor>(ChainCableClass, SpawnTransform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Actor)
		{
			continue;
		}
		Actor->SetReplicates(false);
		Actor->FinishSpawning(SpawnTransform);
		if (UFunction* CreateLink = Actor->FindFunction(TEXT("CreateLink")))
		{
			struct FCreateLinkParams
			{
				AActor* Master;
				AActor* Slave;
			};
			FCreateLinkParams Params{Leader, Follower};
			Actor->ProcessEvent(CreateLink, &Params);
			TractionCables.Add(Entry.Key, {Leader, Actor});
		}
		else
		{
			Actor->Destroy();
			UE_LOG(LogMyBondageLife, Warning, TEXT("Traction: ChainCable has no CreateLink"));
		}
	}
}

void AMyBondageLifePlayerController::ClearTractionChains()
{
	for (const auto& Entry : TractionCables)
	{
		if (AActor* Actor = Entry.Value.Actor.Get())
		{
			Actor->Destroy();
		}
	}
	TractionCables.Reset();
}

void AMyBondageLifePlayerController::HandleFriendInteractKeyPressed()
{
	if (bInFurniture) { return; }

	if (bTractionFollower || bKneelApplied) { return; }
	if (bClimaxLocked) { return; }

	// 靠近其他玩家时，G 打开对方的拘束页签（衣柜好友模式 → 拘束）。
	if (NearbyCharacter.IsValid())
	{
		const FString NearbyAccount = NearbyCharacter->GetAccountName();
		if (NearbyAccount.IsEmpty())
		{
			return;
		}

		// 任何玩家都可以按 G 查看对方的拘束；是否能修改由衣柜内的权限判断。
		if (UMyBondageLifeAccountSubsystem* FriendAccount = GetGameInstance()
			? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
		{
			FriendAccount->RequestUserProfile(NearbyAccount);
		}

	OpenFriendWardrobe(NearbyAccount);
	if (WardrobeWidget)
	{
		WardrobeWidget->SelectTab(2);
	}
	return;
	}
}

// ---------------------------------------------------------------------------
// 固定式家具
// ---------------------------------------------------------------------------
FString AMyBondageLifePlayerController::GetFurnitureHostAccount() const
{
	// 家具归属永远是「当前房间的房主」：托管时就是自己，加入时是房主账号。
	// 绝不使用本机账号兜底，否则会把占用写到自己的房间（曾经的严重 bug）。
	const UMyBondageLifeRoomSubsystem* Rooms = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeRoomSubsystem>() : nullptr;
	if (!Rooms)
	{
		return FString();
	}

	const FString Host = Rooms->GetCurrentRoomHostAccount();
	if (!Host.IsEmpty())
	{
		return Host;
	}

	// 兜底：托管时用自己的账号（加入房间但房主账号缺失时不猜）。
	if (const UMyBondageLifeSessionSubsystem* Session = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr)
	{
		if (Session->IsHosting())
		{
			if (const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
				? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
			{
				return Account->GetAccountName();
			}
		}
	}
	return FString();
}
void AMyBondageLifePlayerController::RefreshFurnitureStatePeriodic()
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	// 若我的某个被牵引者已进入家具，自动结束该条牵引（服务端只允许 leader 停止）。
	if (Account)
	{
		for (const FString& Follower : Account->GetTractionFollowers())
		{
			for (const FMyBondageLifeFurnitureState& F : Account->GetFurnitureStates())
			{
				if (!F.Occupant.IsEmpty() && F.Occupant.Equals(Follower, ESearchCase::IgnoreCase))
				{
					Account->StopTraction(Follower);
					break;
				}
			}
		}
	}

	const FString Host = GetFurnitureHostAccount();
	if (Account && !Host.IsEmpty())
	{
		if (!Account->GetFurnitureHostAccount().Equals(Host, ESearchCase::IgnoreCase))
		{
			// 换了房间：清掉旧房间的家具占用，防止把别人房间的锁带过来。
			Account->FurnitureStates.Reset();
			PendingFurnitureKey.Reset();
			const auto* Session = GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>();
			if (bInFurniture && (!Session || !Session->IsDedicatedConnection()))
			{
				DetachFromFurniture(false);
			}
		}
		Account->RefreshFurnitureState(Host);
		Account->RefreshDoorStates(Host);
	}
}

bool AMyBondageLifePlayerController::CanLockOccupant(const FMyBondageLifeFurnitureState& State) const
{
	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account || State.Occupant.IsEmpty())
	{
		return false;
	}

	const FString Me = Account->GetAccountName();
	// 占用者自己不能上锁。
	if (State.Occupant.Equals(Me, ESearchCase::IgnoreCase))
	{
		return false;
	}

	// 房主或被占用者的契约主人。
	if (State.HostAccount.Equals(Me, ESearchCase::IgnoreCase))
	{
		return true;
	}
	return Account->GetContractRoleWith(State.Occupant) == EMyBondageLifeContractRole::Master;
}

bool AMyBondageLifePlayerController::CanUnlockOccupant(const FMyBondageLifeFurnitureState& State) const
{
	const UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account)
	{
		return false;
	}

	const FString Me = Account->GetAccountName();
	const bool bIOccupy = State.Occupant.Equals(Me, ESearchCase::IgnoreCase);
	const bool bIHost = State.HostAccount.Equals(Me, ESearchCase::IgnoreCase);

	// 房主被锁在自己家具里：不能自解（只能安全词/其主人）。
	if (bIHost && bIOccupy)
	{
		return false;
	}
	if (bIHost)
	{
		return true;
	}
	if (!State.Occupant.IsEmpty()
		&& Account->GetContractRoleWith(State.Occupant) == EMyBondageLifeContractRole::Master)
	{
		return true;
	}
	return false;
}

void AMyBondageLifePlayerController::ShowFurnitureHint(const FString& Text)
{
	if (!FurnitureHintWidget)
	{
		UClass* HintClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_SitHint.WBP_SitHint_C"));
		if (!HintClass)
		{
			HintClass = UMyBondageLifeSitHintWidget::StaticClass();
		}
		FurnitureHintWidget = CreateWidget<UMyBondageLifeSitHintWidget>(this, HintClass);
		if (FurnitureHintWidget)
		{
			FurnitureHintWidget->AddToViewport(36);
		}
	}
	if (FurnitureHintWidget)
	{
		// 每帧更新文本，处理控件首帧尚未初始化 HintText 的情况。
		FurnitureHintWidget->SetHintText(Text);
		FurnitureHintWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void AMyBondageLifePlayerController::UpdateFurnitureProximity()
{
	UWorld* World = GetWorld();
	AMyBondageLifeCharacter* OwnPawn = Cast<AMyBondageLifeCharacter>(GetPawn());
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;

	NearbyFurnitureInteractionTarget.Reset();
	NearbyFurnitureFollowerAccount.Reset();
	NearbyDoor = nullptr;
	AMyBondageLifeFurnitureBase* NearbyFurniture = nullptr;
	AMyBondageLifeFurnitureBase* BestFurnitureTarget = nullptr;
	FString FurnitureHint;
	FString FollowerAccount;
	FString FollowerName;
	bool bCheckedFollower = false;
	bool bBestFurnitureTransfer = false;
	double BestFurnitureDistanceSquared = TNumericLimits<double>::Max();
	if (World && OwnPawn && Account)
	{
		double BestInteractionDistance = 260.0;
		const FVector PlayerLocation = OwnPawn->GetActorLocation();
		const bool bHasRoomHost = !GetFurnitureHostAccount().IsEmpty();
		for (TActorIterator<AMyBondageLifeFurnitureBase> It(World); It; ++It)
		{
			AMyBondageLifeFurnitureBase* Furniture = *It;
			if (!IsValid(Furniture))
			{
				continue;
			}
			const double Distance = FVector::Dist(PlayerLocation, Furniture->GetInteractionLocation());
			if (Distance > 260.0 || Distance > Furniture->InteractRange)
			{
				continue;
			}
			if (Distance <= BestInteractionDistance)
			{
				BestInteractionDistance = Distance;
				NearbyFurniture = Furniture;
			}

			const double ActorDistanceSquared = FVector::DistSquared(PlayerLocation, Furniture->GetActorLocation());
			if (!bHasRoomHost || ActorDistanceSquared >= BestFurnitureDistanceSquared)
			{
				continue;
			}

			const FMyBondageLifeFurnitureState* State = Account->FindFurniture(Furniture->GetFurnitureKey());
			FString Hint;
			bool bTransfer = false;
			if (!State || (!State->bLocked && State->Occupant.IsEmpty()))
			{
				const TArray<FString>& Followers = Account->GetTractionFollowers();
				if (Followers.IsEmpty())
				{
					Hint = TEXT("按[R]进入");
				}
				else if (Followers.Num() == 1)
				{
					if (!bCheckedFollower)
					{
						bCheckedFollower = true;
						for (TActorIterator<AMyBondageLifeCharacter> PlayerIt(World); PlayerIt; ++PlayerIt)
						{
							const AMyBondageLifeCharacter* Follower = *PlayerIt;
							if (IsValid(Follower) && Follower->GetAccountName().Equals(Followers[0], ESearchCase::IgnoreCase))
							{
								FollowerAccount = Followers[0];
								FollowerName = Follower->GetCharacterName().ToString();
								break;
							}
						}
					}
					if (!FollowerAccount.IsEmpty())
					{
						const FString& Name = FollowerName.IsEmpty() ? FollowerAccount : FollowerName;
						Hint = FString::Printf(TEXT("按[R]将[%s]放入"), *Name);
						bTransfer = true;
					}
				}
			}
			else if (!State->Occupant.IsEmpty() && !State->bLocked && CanLockOccupant(*State))
			{
				Hint = TEXT("按[R]上锁");
			}
			else if (!State->Occupant.IsEmpty() && State->bLocked && CanUnlockOccupant(*State))
			{
				Hint = TEXT("按[R]解锁");
			}
			if (!Hint.IsEmpty())
			{
				BestFurnitureTarget = Furniture;
				BestFurnitureDistanceSquared = ActorDistanceSquared;
				FurnitureHint = MoveTemp(Hint);
				bBestFurnitureTransfer = bTransfer;
			}
		}
	}

	AMyBondageLifeFurnitureBase* Furniture = ActiveFurniture.Get();
	if (!Furniture)
	{
		Furniture = NearbyFurniture;
	}
	const FMyBondageLifeFurnitureState* State = (Furniture && Account)
		? Account->FindFurniture(Furniture->GetFurnitureKey()) : nullptr;

	const FString Occupant = State ? State->Occupant : FString();
	const FString OccupantName = State && !State->OccupantName.IsEmpty()
		? State->OccupantName : Occupant;
	const FString OccupantText = Occupant.IsEmpty()
		? FString(TEXT("空闲中"))
		: FString::Printf(TEXT("%s正在使用中..."), *OccupantName);

	if (MainHudWidget && Furniture)
	{
		MainHudWidget->SetInterFurnitureInfo(true, Furniture->GetFurnitureDisplayName(), OccupantText);

	}
	else if (MainHudWidget)
	{
		MainHudWidget->SetInterFurnitureInfo(false, FString(), FString());
	}

	if (bInFurniture)
	{
		UpdateSeatHint(false);
		if (OwnPawn)
		{
			OwnPawn->bBlockMoveInput = true;
		}
		const bool bMine = ActiveFurniture.IsValid() && State && !State->Occupant.IsEmpty()
			&& State->Occupant.Equals(Account->GetAccountName(), ESearchCase::IgnoreCase);
		const bool bLocked = bMine && State->bLocked;
		if (bWasLockedFurniture && bMine && !bLocked)
		{
			RequestFurnitureOccupancy(Furniture->GetFurnitureKey(), GetFurnitureHostAccount(), false);
		}
		bWasLockedFurniture = bLocked;
		const bool bWaiting = !bMine || FPlatformTime::Seconds() < FurnitureOccupancyDeadline;
		ShowFurnitureHint(bLocked ? TEXT("已被锁，无法逃脱") : bWaiting ? TEXT("正在同步家具状态…") : TEXT("按[R]退出"));
		return;
	}

	AMyBondageLifeSeatBase* Seat = World && OwnPawn && !OwnPawn->IsSitting() && CanUseSeat()
		? FindNearbySeat(*OwnPawn) : nullptr;
	const bool bShowSeatHint = Seat && FVector::DistSquared(OwnPawn->GetActorLocation(), Seat->GetActorLocation())
		< BestFurnitureDistanceSquared;
	UpdateSeatHint(bShowSeatHint);

	if (bShowSeatHint)
	{
		NearbyFurnitureInteractionTarget = Seat;
	}
	else if (BestFurnitureTarget)
	{
		NearbyFurnitureInteractionTarget = BestFurnitureTarget;
		if (bBestFurnitureTransfer)
		{
			NearbyFurnitureFollowerAccount = FollowerAccount;
		}
		ShowFurnitureHint(FurnitureHint);
		return;
	}

	if (FurnitureHintWidget)
	{
		FurnitureHintWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (!NearbyFurniture)
	{
		UpdateDoorProximity(OwnPawn, Account);
	}
}

bool AMyBondageLifePlayerController::HandleFurnitureInteraction(AMyBondageLifeFurnitureBase* Furniture)
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account)
	{
		return false;
	}

	const FString Host = GetFurnitureHostAccount();
	if (Host.IsEmpty())
	{
		// 房间信息还没到：不要发请求，避免把占用写到自己的房间。
		UE_LOG(LogMyBondageLife, Warning, TEXT("Furniture: skip interaction, room host unknown"));
		return false;
	}

	// 已经在家具里：只能退出（被锁时不行）。
	if (bInFurniture)
	{
		AMyBondageLifeFurnitureBase* Active = ActiveFurniture.Get();
		const FMyBondageLifeFurnitureState* State = Active ? Account->FindFurniture(Active->GetFurnitureKey()) : nullptr;
		if (!Active)
		{
			DetachFromFurniture(false);
			return true;
		}
		if (State && State->bLocked)
		{
			ShowFurnitureHint(TEXT("已被锁，无法逃脱"));
			return true;
		}
		RequestFurnitureOccupancy(Active->GetFurnitureKey(), Host, false);
		return true;
	}

	if (!Furniture)
	{
		return false;
	}

	const FMyBondageLifeFurnitureState* State = Account->FindFurniture(Furniture->GetFurnitureKey());
	const FString Key = Furniture->GetFurnitureKey();

	if (!NearbyFurnitureFollowerAccount.IsEmpty())
	{
		const APawn* OwnPawn = GetPawn();
		const double TransferRange = FMath::Min<double>(260.0, Furniture->InteractRange);
		if (bFurnitureFollowerTransferPending || !OwnPawn || Key.IsEmpty()
			|| (State && (State->bLocked || !State->Occupant.IsEmpty()))
			|| Account->GetTractionFollowers().Num() != 1
			|| !Account->HasTractionFollower(NearbyFurnitureFollowerAccount)
			|| FVector::Dist(OwnPawn->GetActorLocation(), Furniture->GetInteractionLocation()) > TransferRange)
		{
			return true;
		}

		bFurnitureFollowerTransferPending = true;
		UnequipHandItemForFurnitureInteraction();
		const TWeakObjectPtr<AMyBondageLifePlayerController> WeakThis(this);
		Account->EnterFurnitureWithFollower(Key, Host, NearbyFurnitureFollowerAccount, [WeakThis](bool bOk)
		{
			if (AMyBondageLifePlayerController* Controller = WeakThis.Get())
			{
				Controller->bFurnitureFollowerTransferPending = false;
				if (!bOk)
				{
					Controller->ShowBoardcastText(TEXT("无法将牵引对象放入家具，请刷新状态后重试。"));
				}
			}
		});
		return true;
	}

	if (!State || (!State->bLocked && State->Occupant.IsEmpty()))
	{
		if (!Account->GetTractionFollowers().IsEmpty())
		{
			return true;
		}
		// 被牵引时进入家具：先结束牵引。
		const FString Leader = Account->GetTractionLeader();
		if (!Leader.IsEmpty())
		{
			Account->StopTraction(Leader);
		}

		RequestFurnitureOccupancy(Key, Host, true);
		return true;
	}

	if (State->Occupant.IsEmpty())
	{
		return true;
	}

	if (!State->bLocked && CanLockOccupant(*State))
	{
		Account->LockFurniture(Key, Host);
		return true;
	}
	if (State->bLocked && CanUnlockOccupant(*State))
	{
		Account->UnlockFurniture(Key, Host);
		return true;
	}

	return true;
}

void AMyBondageLifePlayerController::UpdateDoorProximity(AMyBondageLifeCharacter* OwnPawn, UMyBondageLifeAccountSubsystem* Account)
{
	if (!OwnPawn || !Account || !GetWorld() || bInFurniture)
	{
		return;
	}

	AMyBondageLifeDoor* BestDoor = nullptr;
	float BestDistance = 0.0f;
	bool bHasBest = false;
	for (TActorIterator<AMyBondageLifeDoor> It(GetWorld()); It; ++It)
	{
		AMyBondageLifeDoor* Door = *It;
		if (!IsValid(Door) || Door->GetDoorName().IsEmpty())
		{
			continue;
		}
		const float Distance = FVector::Dist(OwnPawn->GetActorLocation(), Door->GetActorLocation());
		if (Distance <= Door->InteractRange && (!bHasBest || Distance < BestDistance))
		{
			BestDistance = Distance;
			bHasBest = true;
			BestDoor = Door;
		}
	}

	NearbyDoor = BestDoor;
	if (!BestDoor)
	{
		if (FurnitureHintWidget)
		{
			FurnitureHintWidget->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	const FString HostAccount = GetFurnitureHostAccount();
	const bool bIsHost = !HostAccount.IsEmpty()
		&& Account->GetAccountName().Equals(HostAccount, ESearchCase::IgnoreCase);

	FString Text;
	if (BestDoor->IsLocked())
	{
		Text = bIsHost ? TEXT("按[T]解锁") : TEXT("该门已被锁");
	}
	else
	{
		Text = BestDoor->IsOpen() ? TEXT("按[R]关门") : TEXT("按[R]开门");
		if (bIsHost && !BestDoor->IsOpen())
		{
			Text += TEXT("\n按[T]锁门");
		}
	}
	ShowFurnitureHint(Text);
}

bool AMyBondageLifePlayerController::HandleDoorInteraction()
{
	AMyBondageLifeDoor* Door = NearbyDoor.Get();
	if (!Door || Door->GetDoorName().Len() > 64 || Door->GetDoorName().IsEmpty())
	{
		return false;
	}
	if (!Door || bInFurniture || Door->IsLocked())
	{
		return false;
	}

	const bool bOpen = !Door->IsOpen();
	ServerRequestDoorOpen(Door, bOpen);
	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->RequestDoorOpen(GetFurnitureHostAccount(), Door->GetDoorName(), bOpen);
	}
	return true;
}

void AMyBondageLifePlayerController::HandleDoorLockKeyPressed()
{
	AMyBondageLifeDoor* Door = NearbyDoor.Get();
	if (!Door || bInFurniture || Door->IsOpen())
	{
		return;
	}
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	const FString HostAccount = GetFurnitureHostAccount();
	if (!Account || HostAccount.IsEmpty()
		|| !Account->GetAccountName().Equals(HostAccount, ESearchCase::IgnoreCase))
	{
		return;
	}

	const bool bLock = !Door->IsLocked();
	ServerRequestDoorLock(Door, bLock);
	Account->RequestDoorLock(HostAccount, Door->GetDoorName(), bLock);
}

void AMyBondageLifePlayerController::ApplyDoorStates()
{
	const auto* Session = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr;
	if (Session && Session->IsDedicatedConnection()) { return; }
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account || !GetWorld())
	{
		return;
	}

	for (TActorIterator<AMyBondageLifeDoor> It(GetWorld()); It; ++It)
	{
		AMyBondageLifeDoor* Door = *It;
		if (!IsValid(Door) || Door->GetDoorName().IsEmpty())
		{
			continue;
		}
		if (const FMyBondageLifeDoorState* State = Account->FindDoor(Door->GetDoorName()))
		{
			Door->ApplyStateLocal(State->bOpen, State->bLocked);
		}
	}
}

void AMyBondageLifePlayerController::ServerRequestDoorOpen_Implementation(AMyBondageLifeDoor* Door, bool bOpen)
{
	if (!IsValid(Door) || Door->IsLocked() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	Door->ApplyOpenState(bOpen);
}

void AMyBondageLifePlayerController::ServerRequestDoorLock_Implementation(AMyBondageLifeDoor* Door, bool bLock)
{
	if (!IsValid(Door) || Door->IsOpen() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const FString HostAccount = GetFurnitureHostAccount();
	if (HostAccount.IsEmpty())
	{
		return;
	}

	// 监听服务器上 Account 永远是房主账号，必须额外区分远端客机：
	// 只有本地控制器（房主自己）或账号确实等于房主的调用者才能锁门。
	FString CallerAccount;
	if (const AMyBondageLifeCharacter* CallerPawn = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		CallerAccount = CallerPawn->GetAccountName();
	}
	if (CallerAccount.IsEmpty())
	{
		if (const APlayerState* CallerState = GetPlayerState<APlayerState>())
		{
			CallerAccount = CallerState->GetPlayerName();
		}
	}
	if (!IsLocalController() && !CallerAccount.Equals(HostAccount, ESearchCase::IgnoreCase))
	{
		return;
	}
	Door->ApplyLockedState(bLock);
}

// ---------------------------------------------------------------------------
// 挣扎 QTE
// ---------------------------------------------------------------------------
bool AMyBondageLifePlayerController::TryStartStruggleFromSlot(int32 Slot)
{
	// 依赖物上锁时不允许移除前置，也不进入挣扎。
	if (!CanRemoveRestraintFromSlot(FString(), Slot))
	{
		return true;
	}
	if (bStruggleActive)
	{
		return true;
	}
	AMyBondageLifeCharacter* StrugglingChar = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (!StrugglingChar)
	{
		return false;
	}

	// 上身（2）以外的槽位：必须先解除上身拘束。
	if (Slot != 2 && !StrugglingChar->GetRestraintItemIdForSlot(2).IsNone())
	{
		ShowBoardcastText(TEXT("你必须先解除上身拘束"));
		return true;
	}

	const FName ItemId = StrugglingChar->GetRestraintItemIdForSlot(Slot);
	if (ItemId.IsNone())
	{
		return false;
	}
	if (StrugglingChar->HasRunningGearThreeElectricToy())
	{
		TriggerElectricRemovalPenalty();
		return true;
	}
	// 当前电击频率不为 0 时强制进入挣扎，不再受“启用挣扎小游戏”设置影响。
	const bool bForcedByElectric = StrugglingChar->GetRestraintElecTotal() > 0.0f;
	if (!bForcedByElectric && !MyBondageLifeLocalSettings::GetToggle(MyBondageLifeLocalSettings::StruggleMinigame))
	{
		return false;
	}
	const FMyBondageLifeRestraintItem* Item = FMyBondageLifeRestraintCatalog::Find(ItemId);
	if (!Item || Item->StruggleTime <= 0.0f || Item->StruggleLevel <= 0)
	{
		return false;
	}

	StruggleSlot = Slot;
	StruggleItemId = ItemId;
	StruggleRoundDuration = Item->StruggleTime;
	StruggleTimeLeft = StruggleRoundDuration;
	bStruggleActive = true;
	StruggleRound = 0;
	StruggleIndex = 0;

	// 关闭衣柜、隐藏主 HUD
	if (WardrobeWidget)
	{
		WardrobeWidget->SetPanelOpen(false);
	}
	if (MainHudWidget)
	{
		MainHudWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	// 创建 QTE 面板
	UClass* WidgetClass = LoadClass<UMyBondageLifeQTEWidget>(nullptr, TEXT("/Game/UI/WBP_QTE.WBP_QTE_C"));
	if (!WidgetClass)
	{
		WidgetClass = UMyBondageLifeQTEWidget::StaticClass();
	}
	StruggleWidget = CreateWidget<UMyBondageLifeQTEWidget>(this, WidgetClass);
	if (!StruggleWidget)
	{
		bStruggleActive = false;
		if (MainHudWidget) { MainHudWidget->SetVisibility(ESlateVisibility::Visible); }
		return false;
	}
	StruggleWidget->AddToViewport(90);

	// 禁用角色操作，仅保留 QTE 按键
	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);
	StrugglingChar->bBlockMoveInput = true;

	if (StrugglingChar->GetGagActive())
	{
		// 服务器播放并 Multicast 堵嘴音效；开始挣扎不受聊天音效冷却限制。
		StrugglingChar->ServerPlayGagSoundForStruggle();
	}
	PlayStruggleEmote();

	StruggleWidget->SetStruggleProgress(1.0f);
	StartStruggleRound();

	GetWorldTimerManager().SetTimer(StruggleTickTimer, this,
		&AMyBondageLifePlayerController::TickStruggle, 0.02f, true);
	return true;
}

void AMyBondageLifePlayerController::TriggerElectricRemovalPenalty()
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	AMyBondageLifeCharacter* Self = Cast<AMyBondageLifeCharacter>(GetPawn());

	// 关闭衣柜及选择器等二级面板，再由服务器执行电击。
	if (WardrobeWidget)
	{
		WardrobeWidget->SetPanelOpen(false);
	}
	ServerRequestSelfElectricPenalty();

	FString CharName = Account ? Account->GetCharacterName() : FString();
	if (CharName.IsEmpty() && Self)
	{
		CharName = Self->GetCharacterName().ToString();
	}
	if (CharName.IsEmpty() && Account)
	{
		CharName = Account->GetAccountName();
	}
	if (Account)
	{
		Account->BroadcastSystemText(
			FString::Printf(TEXT("%s尝试解除拘束，被电击惩罚直接打断了"), *CharName), FString());
	}
	UE_LOG(LogMyBondageLife, Log, TEXT("Struggle: electric penalty for %s."), *CharName);
}

void AMyBondageLifePlayerController::RequestRestraintElectricShock(const FString& InTargetAccount,
	const FString& InItemId, int32 Slot, const FString& InTargetDisplayName)
{
	if (!IsLocalController() || Slot < 0)
	{
		return;
	}
	ServerRequestRestraintElectricShock(InTargetAccount, Slot);
	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->AnnounceRestraintShock(InTargetAccount, InItemId, InTargetDisplayName);
	}
}

void AMyBondageLifePlayerController::ServerRequestRestraintElectricShock_Implementation(
	const FString& InTargetAccount, int32 Slot)
{
	if (!HasAuthority())
	{
		return;
	}

	AMyBondageLifeCharacter* TargetCharacter = nullptr;
	if (InTargetAccount.IsEmpty())
	{
		TargetCharacter = Cast<AMyBondageLifeCharacter>(GetPawn());
	}
	else
	{
		for (TActorIterator<AMyBondageLifeCharacter> It(GetWorld()); It; ++It)
		{
			if (It->GetAccountName().Equals(InTargetAccount, ESearchCase::IgnoreCase))
			{
				TargetCharacter = *It;
				break;
			}
		}
	}
	if (!TargetCharacter)
	{
		return;
	}

	const FName ItemId = TargetCharacter->GetRestraintItemIdForSlot(Slot);
	const FMyBondageLifeRestraintItem* Item = ItemId.IsNone()
		? nullptr : FMyBondageLifeRestraintCatalog::Find(ItemId);
	if (!Item || !Item->IsElectricToy())
	{
		return;
	}
	// 直接电击不检查开机状态和当前电击频率。
	TargetCharacter->ForceElectricShock();
}

void AMyBondageLifePlayerController::ServerRequestSelfElectricPenalty_Implementation()
{
	if (!HasAuthority())
	{
		return;
	}
	AMyBondageLifeCharacter* Self = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (Self && Self->HasRunningGearThreeElectricToy())
	{
		Self->ForceElectricShock();
	}
}

void AMyBondageLifePlayerController::PlayStruggleEmote()
{
	if (auto* ActionPawn = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		ActionPawn->SetRoomActionAnimation(false, true);
	}
}

void AMyBondageLifePlayerController::StartStruggleRound()
{
	if (!bStruggleActive || !StruggleWidget)
	{
		return;
	}
	if (StruggleRound >= 3)
	{
		FinishStruggle();
		return;
	}

	const FMyBondageLifeRestraintItem* Item = FMyBondageLifeRestraintCatalog::Find(StruggleItemId);
	const int32 Level = Item ? FMath::Max(1, Item->StruggleLevel) : 1;

	StruggleSequence.Reset();
	for (int32 Index = 0; Index < Level; ++Index)
	{
		StruggleSequence.Add(FMath::RandRange(0, 3));
	}
	StruggleIndex = 0;
	StruggleTimeLeft = StruggleRoundDuration;

	StruggleWidget->SetStruggleProgress(1.0f);
	StruggleWidget->CreateQTEBlock(StruggleSequence, this);
}

void AMyBondageLifePlayerController::TickStruggle()
{
	if (!bStruggleActive)
	{
		return;
	}

	StruggleTimeLeft -= 0.02f;
	if (StruggleTimeLeft <= 0.0f)
	{
		StruggleTimeLeft = 0.0f;
		if (StruggleWidget)
		{
			StruggleWidget->SetStruggleProgress(0.0f);
		}
		FailStruggle();
		return;
	}

	if (StruggleWidget && StruggleRoundDuration > 0.0f)
	{
		StruggleWidget->SetStruggleProgress(StruggleTimeLeft / StruggleRoundDuration);
	}
}

void AMyBondageLifePlayerController::HandleStruggleKeyPressed(FKey Key)
{
	if (!bStruggleActive || bStrugglePendingFail)
	{
		return;
	}

	int32 Direction = -1;
	if (Key == EKeys::W || Key == EKeys::Up) { Direction = 0; }
	else if (Key == EKeys::S || Key == EKeys::Down) { Direction = 1; }
	else if (Key == EKeys::A || Key == EKeys::Left) { Direction = 2; }
	else if (Key == EKeys::D || Key == EKeys::Right) { Direction = 3; }
	else { return; }

	CheckStruggleDirection(Direction);
}

void AMyBondageLifePlayerController::CheckStruggleDirection(int32 Direction)
{
	if (!bStruggleActive || bStrugglePendingFail || !StruggleSequence.IsValidIndex(StruggleIndex))
	{
		return;
	}

	if (StruggleSequence[StruggleIndex] != Direction)
	{
		FailStruggle();
		return;
	}

	++StruggleIndex;
	if (StruggleWidget)
	{
		StruggleWidget->SuccessQTEClick();
	}

	if (StruggleIndex >= StruggleSequence.Num())
	{
		++StruggleRound;
		if (StruggleRound >= 3)
		{
			FinishStruggle();
		}
		else
		{
			StartStruggleRound();
		}
	}
}

void AMyBondageLifePlayerController::FailStruggle()
{
	if (!bStruggleActive || bStrugglePendingFail)
	{
		return;
	}
	bStrugglePendingFail = true;
	GetWorldTimerManager().ClearTimer(StruggleTickTimer);

	if (StruggleWidget)
	{
		StruggleWidget->FailQTEClick();
	}
	// 让蓝图播完失败反馈（0.5 秒）后再关闭面板、恢复 HUD 和广播。
	GetWorldTimerManager().SetTimer(StruggleTickTimer, this,
		&AMyBondageLifePlayerController::ExecuteStruggleFail, 0.5f, false);
}

void AMyBondageLifePlayerController::ExecuteStruggleFail()
{
	ShowBoardcastText(TEXT("挣扎失败~再继续尝试吧"));
	CleanupStruggle(false);
}

void AMyBondageLifePlayerController::FinishStruggle()
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	AMyBondageLifeCharacter* StrugglingChar = Cast<AMyBondageLifeCharacter>(GetPawn());
	const FMyBondageLifeRestraintItem* Item = FMyBondageLifeRestraintCatalog::Find(StruggleItemId);

	ShowBoardcastText(TEXT("成功挣脱~"));
	if (Account && StrugglingChar)
	{
		const FString CharName = Account->GetCharacterName();
		const FString ItemName = Item ? Item->Name : StruggleItemId.ToString();
		Account->BroadcastSystemText(FString::Printf(TEXT("%s成功挣脱了%s"), *CharName, *ItemName), FString());
	}
	if (Account && StruggleSlot != INDEX_NONE)
	{
		Account->UnequipRestraint(StruggleSlot);
	}

	const int32 SuccessSlot = StruggleSlot;
	CleanupStruggle(true);

	// 成功：自动打开衣柜并切到拘束页
	ToggleWardrobe();
	if (WardrobeWidget)
	{
		WardrobeWidget->BP_SelectTab(2);
	}
	UE_LOG(LogMyBondageLife, Log, TEXT("Struggle: success, slot=%d"), SuccessSlot);
}

void AMyBondageLifePlayerController::CleanupStruggle(bool bSuccess)
{
	bStruggleActive = false;
	bStrugglePendingFail = false;
	GetWorldTimerManager().ClearTimer(StruggleTickTimer);

	if (StruggleWidget)
	{
		StruggleWidget->RemoveFromParent();
		StruggleWidget = nullptr;
	}

	if (MainHudWidget)
	{
		MainHudWidget->SetVisibility(ESlateVisibility::Visible);
	}

	SetIgnoreMoveInput(false);
	SetIgnoreLookInput(false);
	if (AMyBondageLifeCharacter* StrugglingChar = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		StrugglingChar->bBlockMoveInput = false;
		StrugglingChar->SetRoomActionAnimation(false, false);
	}

	StruggleSequence.Reset();
	StruggleIndex = 0;
	StruggleRound = 0;
	StruggleSlot = INDEX_NONE;
	StruggleItemId = NAME_None;
}

void AMyBondageLifePlayerController::InterruptStruggleForElectric()
{
	if (bStruggleActive)
	{
		CleanupStruggle(false);
	}
}

void AMyBondageLifePlayerController::SetFunctionButtonListVisible(bool bVisible)
{
	if (!MainHudWidget || !MainHudWidget->WidgetTree)
	{
		return;
	}

	if (UWidget* List = MainHudWidget->WidgetTree->FindWidget(TEXT("W_FunctionBtnList")))
	{
		List->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}


void AMyBondageLifePlayerController::AttachToFurniture(AMyBondageLifeFurnitureBase* Furniture)
{
	AMyBondageLifeCharacter* OwnPawn = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (!Furniture || !OwnPawn)
	{
		return;
	}

	ActiveFurniture = Furniture;
	bWasLockedFurniture = false;
	Furniture->AdaptToOccupant(OwnPawn);
	if (Furniture->GetSound())
	{
		ServerSetFurnitureSound(Furniture->GetSound(), Furniture->GetActorLocation(), true);
	}
	if (AMyBondageLifeCharacter* FurniturePawn = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		FurniturePawn->SetFurnitureIgnoredRestraintSlots(Furniture->GetIgnoredRestraintSlots());
		FurniturePawn->SetFurnitureIgnoreHeelPublic(Furniture->GetIgnoreHeelOffset());
	}
	bInFurniture = true;
	StartFurnitureFacingTimer();

	// 视角接管：若家具配置了相机点，用它生成临时 CameraActor。
	if (USceneComponent* CamPoint = Furniture->GetInteractionCameraComponent())
	{
		UE_LOG(LogMyBondageLife, Log, TEXT("Furniture: camera=%s"), *CamPoint->GetName());
	}
	else
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Furniture: InteractionCamera not found (name it exactly InteractionCamera)"));
	}

	if (USceneComponent* CamPoint = Furniture->GetInteractionCameraComponent())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		FurnitureCameraActor = GetWorld()->SpawnActor<AActor>(ACameraActor::StaticClass(), CamPoint->GetComponentTransform(), Params);
		if (FurnitureCameraActor)
		{
			FurnitureCameraBaseTransform = FurnitureCameraActor->GetActorTransform();
			FurnitureCameraPanOffset = FVector::ZeroVector;
			FurnitureCameraLookOffset = FRotator::ZeroRotator;
			if (ACameraActor* FurnitureCam = Cast<ACameraActor>(FurnitureCameraActor))
			{
				if (UCameraComponent* CameraComp = FurnitureCam->GetCameraComponent())
				{
					FurnitureCameraBaseFOV = CameraComp->FieldOfView;
				}
			}
		}
		if (FurnitureCameraActor)
		{
			SetViewTargetWithBlend(FurnitureCameraActor, 0.25f);
		}
	}

	OwnPawn->bBlockMoveInput = true;
	// 交互期间关闭角色碰撞（含自定义 Fur 通道），避免卡进家具模型/坐在笼子上。
	if (UCapsuleComponent* Capsule = OwnPawn->GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (USkeletalMeshComponent* CharMesh = OwnPawn->GetMesh())
	{
		CharMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	OwnPawn->ApplyFullAnmi(true);
	OwnPawn->ServerSetFullAnmi(true);
	// 交互任何 MyBondageLifeFurnitureBase 家具时隐藏主界面功能按钮列表。
	SetFunctionButtonListVisible(false);
	FTransform SocketTransform = Furniture->GetInteractionTransform();
	if (const UCapsuleComponent* Capsule = OwnPawn->GetCapsuleComponent())
	{
		SocketTransform.AddToTranslation(FVector(0.0f, 0.0f, Capsule->GetScaledCapsuleHalfHeight()));
	}
	// 家具组件可能带缩放：只取位置/朝向，避免角色被家具缩放放大。
	SocketTransform.SetScale3D(OwnPawn->GetActorScale3D());
	OwnPawn->GetCharacterMovement()->StopMovementImmediately();
	OwnPawn->GetCharacterMovement()->DisableMovement();
	OwnPawn->SetActorLocationAndRotation(SocketTransform.GetLocation(),
		FRotator(0.0, SocketTransform.Rotator().Yaw, 0.0), false, nullptr, ETeleportType::TeleportPhysics);
	OwnPawn->ServerTeleportToFurniture(Furniture->GetFurnitureKey());

	if (UAnimMontage* Montage = Furniture->GetInteractionMontage())
	{
		OwnPawn->PlayAnimMontage(Montage);            // 本地立即播放
		OwnPawn->ServerPlayFurnitureMontage(Montage); // 同步给其他人
	}
}

void AMyBondageLifePlayerController::DetachFromFurniture(bool bMoveForward)
{
	SetFunctionButtonListVisible(true);
	if (ActiveFurniture.IsValid() && ActiveFurniture->GetSound())
	{
		ServerSetFurnitureSound(ActiveFurniture->GetSound(), ActiveFurniture->GetActorLocation(), false);
	}
	AMyBondageLifeCharacter* OwnPawn = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (OwnPawn)
	{
		OwnPawn->bBlockMoveInput = false;
		OwnPawn->ServerLeaveFurniture(bMoveForward);
		if (ActiveFurniture.IsValid() && !OwnPawn->HasAuthority())
		{
			ActiveFurniture->ReleaseOccupantScale(OwnPawn);
		}
		OwnPawn->ApplyFullAnmi(false);
		OwnPawn->ServerSetFullAnmi(false);
		OwnPawn->ServerStopFurnitureMontage();
	}
	if (FurnitureCameraActor)
	{
		SetViewTargetWithBlend(OwnPawn, 0.25f);
		FurnitureCameraActor->Destroy();
		FurnitureCameraActor = nullptr;
	}

	GetWorldTimerManager().ClearTimer(FurnitureFacingTimer);

	ActiveFurniture = nullptr;
	if (AMyBondageLifeCharacter* FurniturePawn = Cast<AMyBondageLifeCharacter>(GetPawn()))
	{
		FurniturePawn->SetFurnitureIgnoredRestraintSlots(TArray<uint8>());
	}
	bInFurniture = false;
	bWasLockedFurniture = false;
	PendingFurnitureKey.Reset();
	LastFurnitureHint.Reset();
}



void AMyBondageLifePlayerController::SyncFurnitureCameraPostProcess()
{
	ACameraActor* CamActor = Cast<ACameraActor>(FurnitureCameraActor);
	AMyBondageLifeCharacter* OwnPawn = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (!CamActor || !OwnPawn)
	{
		return;
	}

	UCameraComponent* TargetCam = CamActor->GetCameraComponent();
	UCameraComponent* SourceCam = OwnPawn->FindComponentByClass<UCameraComponent>();
	if (!TargetCam || !SourceCam)
	{
		return;
	}

	// 重新进房自动吸附时，视角可能被 Possess 重置：这里保证始终看家具相机。
	if (GetViewTarget() != CamActor)
	{
		SetViewTargetWithBlend(CamActor, 0.25f);
	}

	// 家具相机沿用角色相机的全部后期处理（盲视/性欲粉雾/景深等）。
	TargetCam->PostProcessSettings = SourceCam->PostProcessSettings;
	TargetCam->PostProcessBlendWeight = SourceCam->PostProcessBlendWeight;
}
void AMyBondageLifePlayerController::AlignFurnitureFacingTick()
{
	AMyBondageLifeCharacter* OwnPawn = Cast<AMyBondageLifeCharacter>(GetPawn());
	AMyBondageLifeFurnitureBase* Furniture = ActiveFurniture.Get();

	// 最多校正 20 秒（3 秒一次，约 7 次）后停止，避免常驻开销。
	if (!bInFurniture || !OwnPawn || !Furniture || ++FurnitureFacingTicks > 7)
	{
		GetWorldTimerManager().ClearTimer(FurnitureFacingTimer);
		return;
	}

	const FRotator FaceRotation(0.0f, Furniture->GetInteractionTransform().Rotator().Yaw, 0.0f);
	OwnPawn->SetActorRotation(FaceRotation);
	SetControlRotation(FaceRotation);
}

void AMyBondageLifePlayerController::StartFurnitureFacingTimer()
{
	GetWorldTimerManager().ClearTimer(FurnitureFacingTimer);
	FurnitureFacingTicks = 0;
	AlignFurnitureFacingTick();          // 进入时立刻校正一次
	GetWorldTimerManager().SetTimer(FurnitureFacingTimer, this,
		&AMyBondageLifePlayerController::AlignFurnitureFacingTick, 3.0f, true);
}
void AMyBondageLifePlayerController::RequestFurnitureOccupancy(const FString& FurnitureId, const FString& Host, bool bEnter)
{
	if (FurnitureId.IsEmpty() || Host.IsEmpty() || FPlatformTime::Seconds() < FurnitureOccupancyDeadline)
	{
		return;
	}
	auto* Account = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>();
	if (!Account)
	{
		return;
	}
	if (bEnter)
	{
		UnequipHandItemForFurnitureInteraction();
	}
	// The HTTP request times out in eight seconds. Bound the input lock even if room teardown drops the callback.
	const double Deadline = FPlatformTime::Seconds() + 10.0;
	FurnitureOccupancyDeadline = Deadline;
	const TWeakObjectPtr<AMyBondageLifePlayerController> WeakThis(this);
	Account->SetFurnitureOccupancy(FurnitureId, Host, bEnter, [WeakThis, Deadline, Host, bEnter](bool bOk, const FString& Error)
	{
		auto* Controller = WeakThis.Get();
		if (!Controller || Controller->FurnitureOccupancyDeadline != Deadline
			|| !Controller->GetFurnitureHostAccount().Equals(Host, ESearchCase::IgnoreCase))
		{
			return;
		}
		Controller->FurnitureOccupancyDeadline = 0.0;
		if (!bOk)
		{
			Controller->ShowBoardcastText(Error == TEXT("LOCKED_CANNOT_EXIT") ? TEXT("已被锁，无法逃脱")
				: bEnter ? TEXT("暂时无法进入家具，请稍后重试。") : TEXT("暂时无法退出家具，请稍后重试。"));
		}
	});
}

void AMyBondageLifePlayerController::ApplyFurnitureState()
{
	auto* GameInstance = GetGameInstance();
	auto* FurniturePawn = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (!GameInstance)
	{
		return;
	}

	FString DesiredKey;
	const auto* Session = GameInstance->GetSubsystem<UMyBondageLifeSessionSubsystem>();
	if (Session && Session->IsDedicatedConnection())
	{
		// The dedicated game server owns movement and collision. Follow its replicated occupancy.
		if (!FurniturePawn) { return; }
		DesiredKey = FurniturePawn->GetOccupiedFurnitureKey();
	}
	else
	{
		const auto* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>();
		const FString Host = GetFurnitureHostAccount();
		if (!Account || Host.IsEmpty() || !Account->GetFurnitureHostAccount().Equals(Host, ESearchCase::IgnoreCase))
		{
			return;
		}
		for (const FMyBondageLifeFurnitureState& Item : Account->GetFurnitureStates())
		{
			if (!Item.Occupant.IsEmpty() && Item.Occupant.Equals(Account->GetAccountName(), ESearchCase::IgnoreCase))
			{
				DesiredKey = Item.FurnitureId;
				break;
			}
		}
	}

	if (bInFurniture && ActiveFurniture.IsValid()
		&& ActiveFurniture->GetFurnitureKey().Equals(DesiredKey, ESearchCase::IgnoreCase))
	{
		PendingFurnitureKey.Reset();
		return;
	}
	if (bInFurniture)
	{
		DetachFromFurniture(true);
	}
	PendingFurnitureKey = DesiredKey;
	if (auto* Furniture = FurniturePawn ? AMyBondageLifeFurnitureBase::FindByKey(GetWorld(), DesiredKey) : nullptr)
	{
		UnequipHandItemForFurnitureInteraction();
		AttachToFurniture(Furniture);
		PendingFurnitureKey.Reset();
	}
}

namespace
{
	/** 语吃：把文本按分隔符切成片段，返回首段起点 / 末段终点。 */
	static bool FindFirstAndLastToken(const FString& Text, int32& OutFirstStart, int32& OutFirstEnd, int32& OutLastStart, int32& OutLastEnd)
	{
		auto IsSeparator = [](TCHAR Ch)
		{
			static const FString Separators = TEXT(" \t\r\n,.;:!?，。、；：！？…~～-—");
			return Separators.Contains(FString::Chr(Ch));
		};

		OutFirstStart = INDEX_NONE;
		for (int32 Index = 0; Index < Text.Len(); ++Index)
		{
			if (!IsSeparator(Text[Index]))
			{
				OutFirstStart = Index;
				break;
			}
		}
		if (OutFirstStart == INDEX_NONE)
		{
			return false;
		}

		OutFirstEnd = OutFirstStart;
		for (int32 Index = OutFirstStart; Index < Text.Len(); ++Index)
		{
			if (IsSeparator(Text[Index]))
			{
				break;
			}
			OutFirstEnd = Index + 1;
		}

		OutLastEnd = INDEX_NONE;
		for (int32 Index = Text.Len() - 1; Index >= 0; --Index)
		{
			if (!IsSeparator(Text[Index]))
			{
				OutLastEnd = Index + 1;
				break;
			}
		}
		if (OutLastEnd == INDEX_NONE)
		{
			return false;
		}

		OutLastStart = OutLastEnd - 1;
		for (int32 Index = OutLastEnd - 1; Index >= 0; --Index)
		{
			if (IsSeparator(Text[Index]))
			{
				break;
			}
			OutLastStart = Index;
		}

		return true;
	}

	/** 语吃（性欲 ≥ 40）：头部或尾部叠词；多片段时首段叠头、末段叠尾；≥70 追加语气尾巴。 */
	static FString ApplyLibidoStutter(const FString& InText, float Libido)
	{
		if (Libido < 40.0f || InText.IsEmpty())
		{
			return InText;
		}

		const int32 HeadRepeats = Libido >= 85.0f ? 5 : (Libido >= 70.0f ? 4 : (Libido >= 55.0f ? 3 : 2));
		const int32 TailRepeats = FMath::Clamp(HeadRepeats - 1, 1, 3);

		int32 FirstStart = 0, FirstEnd = 0, LastStart = 0, LastEnd = 0;
		if (!FindFirstAndLastToken(InText, FirstStart, FirstEnd, LastStart, LastEnd))
		{
			return InText;
		}

		FString Result = InText;
		const bool bMultipleTokens = !(FirstStart == LastStart && FirstEnd == LastEnd);

		if (bMultipleTokens)
		{
			// 多片段：首段叠头 + 末段叠尾（示例：薇-薇-薇薇，你好啊-啊）。
			const FString HeadToken = Result.Mid(FirstStart, FirstEnd - FirstStart);
			if (!HeadToken.IsEmpty())
			{
				FString Prefix;
				for (int32 Repeat = 0; Repeat < HeadRepeats; ++Repeat)
				{
					Prefix += HeadToken.Left(1);
					Prefix += TEXT("-");
				}
				Result.InsertAt(FirstStart, Prefix);
			}

			// 末段（插入头部后位置会移动，重新查找一次）。
			if (FindFirstAndLastToken(Result, FirstStart, FirstEnd, LastStart, LastEnd))
			{
				const FString TailToken = Result.Mid(LastStart, LastEnd - LastStart);
				if (TailToken.Len() > 1)
				{
					// 保留结尾标点：把标点临时摘掉，叠加后放回。
					int32 TailBodyEnd = LastEnd;
					while (TailBodyEnd > LastStart)
					{
						const TCHAR Ch = Result[TailBodyEnd - 1];
						if (FString(TEXT(".,!?;:，。、；：！？…~～")).Contains(FString::Chr(Ch)))
						{
							--TailBodyEnd;
						}
						else
						{
							break;
						}
					}

					if (TailBodyEnd > LastStart + 1)
					{
						const FString TailChar = Result.Mid(TailBodyEnd - 1, 1);
						FString TailSuffix;
						for (int32 Repeat = 0; Repeat < TailRepeats; ++Repeat)
						{
							TailSuffix += TailChar;
						}
						Result.InsertAt(TailBodyEnd, TEXT("-") + TailSuffix);
					}
				}
			}
		}
		else if (FMath::FRand() < 0.75f)
		{
			const FString HeadToken = Result.Mid(FirstStart, FirstEnd - FirstStart);
			if (!HeadToken.IsEmpty())
			{
				FString Prefix;
				for (int32 Repeat = 0; Repeat < HeadRepeats; ++Repeat)
				{
					Prefix += HeadToken.Left(1);
					Prefix += TEXT("-");
				}
				Result.InsertAt(FirstStart, Prefix);
			}
		}
		else
		{
			FString TailToken = Result.Mid(LastStart, LastEnd - LastStart);
			int32 TailBodyEnd = LastEnd;
			while (TailBodyEnd > LastStart)
			{
				const TCHAR Ch = Result[TailBodyEnd - 1];
				if (FString(TEXT(".,!?;:，。、；：！？…~～")).Contains(FString::Chr(Ch)))
				{
					--TailBodyEnd;
				}
				else
				{
					break;
				}
			}
			if (TailBodyEnd > LastStart)
			{
				const FString TailChar = Result.Mid(TailBodyEnd - 1, 1);
				FString TailSuffix;
				for (int32 Repeat = 0; Repeat < TailRepeats; ++Repeat)
				{
					TailSuffix += TailChar;
				}
				Result.InsertAt(TailBodyEnd, TEXT("-") + TailSuffix);
			}
		}

		// 性欲 ≥ 70：40% 概率追加语气尾巴。
		if (Libido >= 70.0f && FMath::FRand() < 0.4f)
		{
			static const TCHAR* Endings[] = { TEXT("……❤"), TEXT("…唔…"), TEXT("………啊！！"), TEXT("❤~~") };
			Result += Endings[FMath::RandRange(0, 3)];
		}

		return Result;
	}
}
// ---------------------------------------------------------------------------
// 商店
// ---------------------------------------------------------------------------
void UMyBondageLifeShopItemProxy::HandleClicked()
{
	if (Owner)
	{
		Owner->HandleShopPurchaseFromProxy(this);
	}
}

void AMyBondageLifePlayerController::ShowBoardcastText(const FString& Text)
{
	if (!MainHudWidget)
	{
		return;
	}
	if (UFunction* BoardCastFunction = MainHudWidget->FindFunction(TEXT("CreateBoardCastText")))
	{
		struct FBoardCastParams { FText Text; };
		FBoardCastParams Params;
		Params.Text = FText::FromString(Text);
		MainHudWidget->ProcessEvent(BoardCastFunction, &Params);
	}
}

void AMyBondageLifePlayerController::UpdateShopMoneyText()
{
	if (!ShopPanelWidget || !ShopPanelWidget->WidgetTree)
	{
		return;
	}
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account)
	{
		return;
	}
	UTextBlock* MoneyText = Cast<UTextBlock>(ShopPanelWidget->WidgetTree->FindWidget(TEXT("W_OwnMoney")));
	if (!MoneyText)
	{
		// WBP_ShopPanel 里余额文本的绑定名是 W_Name。
		MoneyText = Cast<UTextBlock>(ShopPanelWidget->WidgetTree->FindWidget(TEXT("W_Name")));
	}
	if (MoneyText)
	{
		MoneyText->SetText(FText::FromString(FString::Printf(TEXT("剩余金钱：%lld"), Account->GetMoney())));
	}
	if (UTextBlock* Coins = Cast<UTextBlock>(ShopPanelWidget->WidgetTree->FindWidget(TEXT("W_Piao"))))
	{
		Coins->SetText(FText::FromString(FString::Printf(TEXT("时尚票根：%lld"), Account->GetSupporterCoinBalance())));
	}
}

void AMyBondageLifePlayerController::RefreshShopGrid()
{
	if (!ShopPanelWidget || !ShopPanelWidget->WidgetTree)
	{
		return;
	}
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account)
	{
		return;
	}

	UPanelWidget* Grid = Cast<UPanelWidget>(ShopPanelWidget->WidgetTree->FindWidget(TEXT("W_ItemGrid")));
	if (!Grid)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Shop: W_ItemGrid not found"));
		return;
	}
	Grid->ClearChildren();
	ShopItemProxies.Reset();

	UClass* ItemWidgetClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_ShopItem.WBP_ShopItem_C"));
	if (!ItemWidgetClass)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Shop: WBP_ShopItem class not found"));
		return;
	}

	const bool bOutfit = ShopTab == TEXT("outfit");
	int32 Index = 0;
	const FString ItemType = bOutfit ? TEXT("outfit") : TEXT("restraint");

	auto AddItem = [&](const FString& ItemId, const FString& Name, float Price, int32 Ticket,
		const TSoftObjectPtr<UTexture2D>& Icon, bool bOwned)
	{
		const auto* Offer = Account->FindShopOffer(ItemType, ItemId);
		const bool bTicket = Ticket > 0;
		if (bTicket != bShopTicketTab ||
			(!bTicket && ((Offer && Offer->Value != TEXT("money")) || (Price <= 0.0f && !Offer))))
		{
			return;
		}
		const int64 ListedPrice = bTicket ? Ticket : Offer ? Offer->Key : FMath::RoundToInt64(Price);
		UUserWidget* ItemWidget = CreateWidget<UUserWidget>(this, ItemWidgetClass);
		if (!ItemWidget)
		{
			return;
		}

		if (UTextBlock* NameText = Cast<UTextBlock>(ItemWidget->WidgetTree->FindWidget(TEXT("W_Name"))))
		{
			NameText->SetText(FText::FromString(Name));
		}
		if (UTextBlock* PriceText = Cast<UTextBlock>(ItemWidget->WidgetTree->FindWidget(TEXT("W_Price"))))
		{
			PriceText->SetVisibility(bTicket ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
			PriceText->SetText(FText::FromString(bOwned
				? FString(TEXT("已拥有")) : FString::Printf(TEXT("￥%lld"), ListedPrice)));
		}
		if (UWidget* TicketBox = ItemWidget->WidgetTree->FindWidget(TEXT("TicketBox")))
		{
			TicketBox->SetVisibility(bTicket ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		}
		if (UTextBlock* TicketText = Cast<UTextBlock>(ItemWidget->WidgetTree->FindWidget(TEXT("W_Ticket"))))
		{
			TicketText->SetText(FText::AsNumber(Ticket));
		}

		// 图片表现完全交给 WBP_ShopItem 的 RefreshButtonImage(Img) 事件，
		// 避免 C++ 再和 WBP_Emote 继承来的 W_Icon/ButtonStyle 打架。
		if (UFunction* RefreshButtonImage = ItemWidget->FindFunction(TEXT("RefreshButtonImage")))
		{
			struct FRefreshButtonImageParams
			{
				UTexture2D* Img = nullptr;
			};
			FRefreshButtonImageParams Params{Icon.LoadSynchronous()};
			ItemWidget->ProcessEvent(RefreshButtonImage, &Params);
		}
		else
		{
			UE_LOG(LogMyBondageLife, Warning,
				TEXT("Shop: WBP_ShopItem has no RefreshButtonImage(Img) event"));
		}

		UButton* BuyButton = Cast<UButton>(ItemWidget->WidgetTree->FindWidget(TEXT("W_BtnImg")));
		if (!BuyButton && ItemWidget->WidgetTree)
		{
		TArray<UWidget*> AllWidgets;
		ItemWidget->WidgetTree->GetAllWidgets(AllWidgets);
		for (UWidget* Candidate : AllWidgets) { if (UButton* Found = Cast<UButton>(Candidate)) { BuyButton = Found; break; } }
	}
	UE_LOG(LogMyBondageLife, Log, TEXT("Shop: item %s button=%s owned=%d"), *ItemId, BuyButton ? TEXT("ok") : TEXT("MISSING"), bOwned ? 1 : 0);

	if (BuyButton)
		{
			if (bOwned)
			{
				BuyButton->SetIsEnabled(false);
				BuyButton->SetColorAndOpacity(FLinearColor(0.35f, 0.35f, 0.35f, 1.0f));
			}
			else
			{
				UMyBondageLifeShopItemProxy* Proxy = NewObject<UMyBondageLifeShopItemProxy>(this);
				Proxy->Owner = this;
				Proxy->ItemId = ItemId;
				Proxy->ItemType = ItemType;
				Proxy->ItemName = Name;
				Proxy->TicketPrice = Ticket;
				BuyButton->SetIsEnabled(!bShopPurchasePending);
				ShopItemProxies.Add(Proxy);
				BuyButton->OnClicked.AddUniqueDynamic(Proxy, &UMyBondageLifeShopItemProxy::HandleClicked);
			}
		}

		// 兼容 GridPanel / UniformGridPanel / 普通容器。
		constexpr int32 ShopGridColumns = 6;
		if (UGridPanel* GridPanel = Cast<UGridPanel>(Grid))
		{
			if (UGridSlot* Slot = GridPanel->AddChildToGrid(ItemWidget))
			{
				Slot->SetColumn(Index % ShopGridColumns);
				Slot->SetRow(Index / ShopGridColumns);
				Slot->SetPadding(FMargin(6.0f));
			}
	}
	else if (UUniformGridPanel* UniformGrid = Cast<UUniformGridPanel>(Grid))
	{
		if (UUniformGridSlot* Slot = UniformGrid->AddChildToUniformGrid(ItemWidget))
		{
			Slot->SetRow(Index / ShopGridColumns);
			Slot->SetColumn(Index % ShopGridColumns);
		}
	}
	else
	{
		Grid->AddChild(ItemWidget);
	}
	++Index;
	};

	if (bOutfit)
	{
		for (const FMyBondageLifeOutfitItem& Item : FMyBondageLifeOutfitCatalog::GetItems())
		{
			const FString Id = Item.ItemId.ToString();
			AddItem(Id, Item.Name, Item.Price, Item.Ticket, Item.Icon, Account->OwnedOutfitIds.Contains(Id));
		}
	}
	else
	{
		for (const FMyBondageLifeRestraintItem& Item : FMyBondageLifeRestraintCatalog::GetItems())
		{
			const FString Id = Item.ItemId.ToString();
			AddItem(Id, Item.Name, Item.Price, Item.Ticket, Item.Icon, Account->OwnedRestraintIds.Contains(Id));
		}
	}

	UpdateShopMoneyText();
}

void AMyBondageLifePlayerController::SelectShopTab(bool bOutfit, bool bTicket)
{
	ShopTab = bOutfit ? TEXT("outfit") : TEXT("restraint");
	bShopTicketTab = bTicket;
	RefreshShopGrid();

	if (!ShopPanelWidget || !ShopPanelWidget->WidgetTree) { return; }

	auto UpdateTab = [this](const TCHAR* Name, bool bSelected)
	{
		if (UButton* Button = Cast<UButton>(ShopPanelWidget->WidgetTree->FindWidget(Name)))
		{
			Button->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, bSelected ? 1.0f : 0.55f));
		}
	};
	UpdateTab(TEXT("W_Switch_Btn_Outfit"), bOutfit && !bTicket);
	UpdateTab(TEXT("W_Switch_Btn_Restraint"), !bOutfit && !bTicket);
	UpdateTab(TEXT("W_Switch_Btn_Outfit_Ticket"), bOutfit && bTicket);
	UpdateTab(TEXT("W_Switch_Btn_Restraint_Ticket"), !bOutfit && bTicket);
}

void AMyBondageLifePlayerController::OpenShop()
{
	if (ShopPanelWidget)
	{
		ShopPanelWidget->SetVisibility(ESlateVisibility::Visible);
		bShopOpen = true;
		RefreshChatInputState();
		SelectShopTab(ShopTab.IsEmpty() || ShopTab == TEXT("outfit"), bShopTicketTab);
		if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
			? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
		{
			Account->RefreshShopCatalog();
			Account->RefreshShopState();
		}
		return;
	}

	UClass* PanelClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_ShopPanel.WBP_ShopPanel_C"));
	if (!PanelClass)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Shop: WBP_ShopPanel class not found"));
		return;
	}

	ShopPanelWidget = CreateWidget<UUserWidget>(this, PanelClass);
	if (!ShopPanelWidget)
	{
		return;
	}
	ShopPanelWidget->AddToViewport(60);
	bShopOpen = true;
	RefreshChatInputState();
	// 面板里的按钮会抢键盘焦点，导致第一次按键被 Slate 吞掉；把焦点交还视口。
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}


	if (UButton* OutfitBtn = Cast<UButton>(ShopPanelWidget->WidgetTree->FindWidget(TEXT("W_Switch_Btn_Outfit"))))
	{
		OutfitBtn->OnClicked.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleShopOutfitTab);
	}
	if (UButton* RestraintBtn = Cast<UButton>(ShopPanelWidget->WidgetTree->FindWidget(TEXT("W_Switch_Btn_Restraint"))))
	{
		RestraintBtn->OnClicked.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleShopRestraintTab);
	}
	if (UButton* TicketOutfit = Cast<UButton>(ShopPanelWidget->WidgetTree->FindWidget(TEXT("W_Switch_Btn_Outfit_Ticket"))))
	{
		TicketOutfit->OnClicked.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleShopOutfitTicketTab);
	}
	if (UButton* TicketRestraint = Cast<UButton>(ShopPanelWidget->WidgetTree->FindWidget(TEXT("W_Switch_Btn_Restraint_Ticket"))))
	{
		TicketRestraint->OnClicked.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleShopRestraintTicketTab);
	}
	if (UButton* CloseBtn = Cast<UButton>(ShopPanelWidget->WidgetTree->FindWidget(TEXT("W_Close"))))
	{
		CloseBtn->OnClicked.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleShopCloseClicked);
	}

	SelectShopTab(true);

	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->RefreshShopCatalog();
		Account->RefreshShopState();
	}
}

void AMyBondageLifePlayerController::CloseShop()
{
	CloseTicketConfirmation();
	if (ShopPanelWidget)
	{
		ShopPanelWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
	bShopOpen = false;
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::ToggleShop()
{
	if (bClimaxLocked || bTractionFollower || bInFurniture)
	{
		return;
	}
	if (bShopOpen)
	{
		CloseShop();
	}
	else
	{
		OpenShop();
	}
}

void AMyBondageLifePlayerController::HandleShopOutfitTab() { SelectShopTab(true); }

void AMyBondageLifePlayerController::HandleShopRestraintTab() { SelectShopTab(false); }

void AMyBondageLifePlayerController::HandleShopOutfitTicketTab() { SelectShopTab(true, true); }

void AMyBondageLifePlayerController::HandleShopRestraintTicketTab() { SelectShopTab(false, true); }

void AMyBondageLifePlayerController::HandleShopPurchaseFromProxy(UMyBondageLifeShopItemProxy* Proxy)
{
	if (!Proxy || !bShopOpen || bShopPurchasePending || TicketConfirmDialog) { return; }
	if (Proxy->TicketPrice <= 0)
	{
		SubmitShopPurchase(Proxy->ItemType, Proxy->ItemId, Proxy->ItemName, 0, false);
		return;
	}

	auto* Account = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>();
	if (!Account) { return; }
	if (Account->GetSupporterCoinBalance() < Proxy->TicketPrice)
	{
		ShowBoardcastText(TEXT("票根不足，无法购买"));
		return;
	}

	const auto* Offer = Account->FindShopOffer(Proxy->ItemType, Proxy->ItemId);
	if (!Account->SupportsTicketPriceConfirmation() || !Offer ||
		Offer->Value != TEXT("supporter_coin") || Offer->Key != Proxy->TicketPrice)
	{
		Account->RefreshShopCatalog();
		ShowBoardcastText(TEXT("票根商品价格尚未同步，请稍后重试"));
		return;
	}

	UClass* DialogClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_ConfirmDialog.WBP_ConfirmDialog_C"));
	UUserWidget* Dialog = DialogClass ? CreateWidget<UUserWidget>(this, DialogClass) : nullptr;
	UWidgetTree* Tree = Dialog ? Dialog->WidgetTree.Get() : nullptr;
	UButton* Confirm = Tree ? Cast<UButton>(Tree->FindWidget(TEXT("Confirm"))) : nullptr;
	UButton* Cancel = Tree ? Cast<UButton>(Tree->FindWidget(TEXT("Cancel"))) : nullptr;
	UTextBlock* Prompt = Tree ? Cast<UTextBlock>(Tree->FindWidget(TEXT("TextInfo"))) : nullptr;
	if (!Confirm || !Cancel || !Prompt)
	{
		ShowBoardcastText(TEXT("购买确认窗口不可用"));
		return;
	}

	TicketConfirmDialog = Dialog;
	TicketConfirmItem = Proxy;
	const FString Name = Proxy->ItemName.IsEmpty() ? Proxy->ItemId : Proxy->ItemName;
	static constexpr TCHAR PromptFormat[] = TEXT("确认使用%d时尚票根来购买%s吗？请谨慎确认，购买后无法退还");
	if (UPanelSlot* PromptSlot = Prompt->Slot)
	{
		auto* RichPrompt = Tree->ConstructWidget<URichTextBlock>();
		auto* Styles = NewObject<UDataTable>(RichPrompt);
		Styles->RowStruct = FRichTextStyleRow::StaticStruct();

		FRichTextStyleRow DefaultRow;
		DefaultRow.TextStyle.SetFont(Prompt->GetFont())
			.SetColorAndOpacity(Prompt->GetColorAndOpacity())
			.SetShadowOffset(Prompt->GetShadowOffset())
			.SetShadowColorAndOpacity(Prompt->GetShadowColorAndOpacity());
		FRichTextStyleRow ProductRow = DefaultRow;
		ProductRow.TextStyle.SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.055f, 0.055f)));
		Styles->AddRow(TEXT("Default"), DefaultRow);
		Styles->AddRow(TEXT("Product"), ProductRow);

		FString SafeName = Name.Replace(TEXT("&"), TEXT("&amp;")).Replace(TEXT("<"), TEXT("&lt;"))
			.Replace(TEXT(">"), TEXT("&gt;")).Replace(TEXT("\""), TEXT("&quot;"));
		const FString Product = FString::Printf(TEXT("<Product>%s</>"), *SafeName);
		RichPrompt->SetTextStyleSet(Styles);
		RichPrompt->SetJustification(ETextJustify::Center);
		RichPrompt->SetAutoWrapText(true);
		RichPrompt->SetWrapTextAt(Prompt->GetWrapTextAt());
		RichPrompt->SetText(FText::FromString(FString::Printf(PromptFormat, Proxy->TicketPrice, *Product)));

		// Replace only this dialog's prompt in its original slot before building Slate.
		PromptSlot->Content = RichPrompt;
		RichPrompt->Slot = PromptSlot;
		Prompt->Slot = nullptr;
	}
	else
	{
		Prompt->SetText(FText::FromString(FString::Printf(PromptFormat, Proxy->TicketPrice, *Name)));
	}
	Confirm->OnClicked.AddUniqueDynamic(this, &AMyBondageLifePlayerController::ConfirmTicketPurchase);
	Cancel->OnClicked.AddUniqueDynamic(this, &AMyBondageLifePlayerController::CloseTicketConfirmation);
	ShopPanelWidget->SetIsEnabled(false);
	Dialog->AddToViewport(300);
}

void AMyBondageLifePlayerController::ConfirmTicketPurchase()
{
	if (!TicketConfirmItem || !TicketConfirmDialog) { return; }
	const FString Type = TicketConfirmItem->ItemType;
	const FString Id = TicketConfirmItem->ItemId;
	const FString Name = TicketConfirmItem->ItemName;
	const int32 Ticket = TicketConfirmItem->TicketPrice;
	CloseTicketConfirmation();
	SubmitShopPurchase(Type, Id, Name, Ticket, true);
}

void AMyBondageLifePlayerController::CloseTicketConfirmation()
{
	if (TicketConfirmDialog)
	{
		TicketConfirmDialog->RemoveFromParent();
		TicketConfirmDialog = nullptr;
		if (ShopPanelWidget) { ShopPanelWidget->SetIsEnabled(true); }
	}
	TicketConfirmItem = nullptr;
}

void AMyBondageLifePlayerController::SubmitShopPurchase(const FString& ItemType, const FString& ItemId,
	const FString& Name, int64 TicketPrice, bool bConfirmed)
{
	if (!bShopOpen || bShopPurchasePending || (TicketPrice > 0 && !bConfirmed)) { return; }
	auto* Account = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>();
	if (!Account) { return; }

	const bool bTicket = TicketPrice > 0;
	const FString Currency = bTicket ? TEXT("supporter_coin") : TEXT("money");
	const auto* Offer = Account->FindShopOffer(ItemType, ItemId);
	if (!Offer || Offer->Value != Currency ||
		(bTicket && (!Account->SupportsTicketPriceConfirmation() || Offer->Key != TicketPrice)))
	{
		Account->RefreshShopCatalog();
		ShowBoardcastText(TEXT("商品信息已变动或尚未同步，请稍后重试"));
		return;
	}
	const int64 Balance = bTicket ? Account->GetSupporterCoinBalance() : Account->GetMoney();
	if (Balance < Offer->Key)
	{
		ShowBoardcastText(bTicket ? TEXT("票根不足，无法购买") : TEXT("金币不足，购买失败"));
		return;
	}

	const FString RequestId = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphens);
	bShopPurchasePending = true;
	bPendingTicketPurchase = bTicket;
	PendingShopItemName = Name.IsEmpty() ? ItemId : Name;
	RefreshShopGrid();
	Account->PurchaseShopItem(ItemType, ItemId, RequestId, Currency, TicketPrice);
}

void AMyBondageLifePlayerController::HandleShopPurchaseFinished(bool bSuccess, const FString& ItemId, const FString& ErrorCode)
{
	const bool bTicket = bPendingTicketPurchase;
	const FString Name = PendingShopItemName.IsEmpty() ? ItemId : PendingShopItemName;
	bShopPurchasePending = false;
	bPendingTicketPurchase = false;
	PendingShopItemName.Reset();
	if (bSuccess)
	{
		ShowBoardcastText(FString::Printf(TEXT("已购买“%s”"), *Name));
	}
	else if (ErrorCode == TEXT("INSUFFICIENT_FUNDS"))
	{
		ShowBoardcastText(bTicket ? TEXT("票根不足，无法购买") : TEXT("余额不足，购买失败"));
	}
	else if (ErrorCode == TEXT("PRICE_CHANGED") || ErrorCode == TEXT("CURRENCY_MISMATCH"))
	{
		GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>()->RefreshShopCatalog();
		ShowBoardcastText(TEXT("商品价格或币种已变动，请重新选择"));
	}
	else
	{
		ShowBoardcastText(FString::Printf(TEXT("购买失败（%s）"), ErrorCode.IsEmpty() ? TEXT("未知错误") : *ErrorCode));
	}

	if (bShopOpen) { RefreshShopGrid(); }
	UpdateShopMoneyText();
}
void AMyBondageLifePlayerController::HandleShopChanged()
{
	UpdateShopMoneyText();
	if (ShopPanelWidget && ShopPanelWidget->GetVisibility() == ESlateVisibility::Visible)
	{
		RefreshShopGrid();
	}
}
void AMyBondageLifePlayerController::HandleShopCloseClicked()
{
	CloseShop();
}
void AMyBondageLifePlayerController::HandleShopKeyPressed()
{
	if (bChatTextInput || IsGameMenuOpen())
	{
		return;
	}
	const bool bWasOpen = bShopOpen;
	ToggleShop();
	if (bShopOpen != bWasOpen)
	{
		PlayUIShortcutClick();
	}
}

// Exports the client shop catalog for syncing the server's price table.
static FAutoConsoleCommand GDumpShopItemsCommand(
	TEXT("mbl.dump_shop_items"),
	TEXT("Export paid shop items to Saved/ShopItems.json"),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		FMyBondageLifeOutfitCatalog::Refresh();
		FMyBondageLifeRestraintCatalog::Refresh();

		TArray<TSharedPtr<FJsonValue>> Entries;
		const auto Append = [&Entries](const TCHAR* Type, const auto& Items)
		{
			for (const auto& Item : Items)
			{
				const bool bTicket = Item.Ticket > 0;
				const int32 Price = bTicket ? Item.Ticket : FMath::RoundToInt(Item.Price);
				if (Price <= 0) { continue; }
				auto Row = MakeShared<FJsonObject>();
				Row->SetStringField(TEXT("itemType"), Type);
				Row->SetStringField(TEXT("itemId"), Item.ItemId.ToString());
				Row->SetStringField(TEXT("name"), Item.Name);
				Row->SetNumberField(TEXT("price"), Price);
				Row->SetStringField(TEXT("currency"), bTicket ? TEXT("supporter_coin") : TEXT("money"));
				Entries.Add(MakeShared<FJsonValueObject>(Row));
			}
		};
		Append(TEXT("outfit"), FMyBondageLifeOutfitCatalog::GetItems());
		Append(TEXT("restraint"), FMyBondageLifeRestraintCatalog::GetItems());

		auto Root = MakeShared<FJsonObject>();
		Root->SetArrayField(TEXT("items"), Entries);
		FString Json;
		const FString FilePath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ShopItems.json"));
		const bool bOk = FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json))
			&& FFileHelper::SaveStringToFile(Json, *FilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogMyBondageLife, Log, TEXT("Shop: dump %d items -> %s (%s)"), Entries.Num(), *FilePath, bOk ? TEXT("ok") : TEXT("failed"));
	}));

// ---------------------------------------------------------------------------
// 任务
// ---------------------------------------------------------------------------
void AMyBondageLifePlayerController::HandleQuestKeyPressed()
{
	if (bTractionFollower || bKneelApplied) { return; }
	UE_LOG(LogMyBondageLife, Log, TEXT("Quest: X pressed open=%d"), bQuestOpen ? 1 : 0);
	if (bChatTextInput || IsGameMenuOpen()) { return; }
	const bool bWasOpen = bQuestOpen;
	ToggleQuest();
	if (bQuestOpen != bWasOpen)
	{
		PlayUIShortcutClick();
	}
}

void AMyBondageLifePlayerController::ToggleQuest()
{
	if (bClimaxLocked || bTractionFollower || bInFurniture) { return; }
	if (bQuestOpen) { CloseQuest(); } else { OpenQuest(); }
}

void AMyBondageLifePlayerController::OpenQuest()
{
	if (!QuestPanelWidget)
	{
		// 与其它面板一致：用具体 C++ 控件类创建，布局在 RebuildWidget 里搭。
		// 优先用你设计的 WBP_QuestPanel（父类需为 UMyBondageLifeQuestPanelWidget）；找不到才用代码版。
		UClass* DesignedClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_QuestPanel.WBP_QuestPanel_C"));
		UClass* UseClass = (DesignedClass && DesignedClass->IsChildOf(UMyBondageLifeQuestPanelWidget::StaticClass()))
			? DesignedClass : UMyBondageLifeQuestPanelWidget::StaticClass();
		UE_LOG(LogMyBondageLife, Log, TEXT("Quest: use class=%s designed=%s"), *UseClass->GetName(), DesignedClass ? TEXT("yes") : TEXT("no"));
		QuestPanelWidget = CreateWidget<UMyBondageLifeQuestPanelWidget>(this, UseClass);
		if (!QuestPanelWidget) { return; }
		Cast<UMyBondageLifeQuestPanelWidget>(QuestPanelWidget)->OnClosed.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleQuestCloseClicked);
		QuestPanelWidget->AddToViewport(60);
		if (UButton* PanelClose = Cast<UButton>(QuestPanelWidget->WidgetTree->FindWidget(TEXT("W_Close"))))
		{
			PanelClose->OnClicked.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleQuestCloseClicked);
			UE_LOG(LogMyBondageLife, Log, TEXT("Quest: bound W_Close"));
		}
		else
		{
			UE_LOG(LogMyBondageLife, Warning, TEXT("Quest: W_Close not found on panel"));
		}
		BindQuestSlotButtons();
		UE_LOG(LogMyBondageLife, Log, TEXT("Quest: created code panel"));
		RefreshQuestPanel();
	}

	QuestPanelWidget->SetVisibility(ESlateVisibility::Visible);
	RefreshQuestPanel();
	if (UMyBondageLifeAccountSubsystem* ContractAccount = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		ContractAccount->RefreshContractState();
	}
	RefreshQuestSlaveList();
	bQuestOpen = true;
	RefreshChatInputState();
	if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().SetAllUserFocusToGameViewport(); }

	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->RefreshQuests();
	}
}

void AMyBondageLifePlayerController::CloseQuest()
{
	if (QuestPanelWidget) { QuestPanelWidget->SetVisibility(ESlateVisibility::Collapsed); }
	bQuestOpen = false;
	RefreshChatInputState();
}

void AMyBondageLifePlayerController::HandleQuestCloseClicked()
{
	CloseQuest();
}

void AMyBondageLifePlayerController::RefreshQuestHud()
{
	if (!MainHudWidget || !MainHudWidget->WidgetTree) { return; }
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account) { return; }

	if (!bQuestOverlayManuallyToggled)
	{
		const auto IsActiveQuest = [](const FMyBondageLifeQuestEntry& Quest)
		{
			return Quest.IsValid() && !Quest.bCompleted;
		};
		SetQuestOverlayVisibility(IsActiveQuest(Account->WeeklyQuest) ||
			Account->DailyQuests.ContainsByPredicate(IsActiveQuest));
	}

	const bool bHasMaster = Account->bHasQuestMaster;
	if (UWidget* Tip = MainHudWidget->WidgetTree->FindWidget(TEXT("W_NoneQuestTip")))
	{
		Tip->SetVisibility(bHasMaster ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
	if (UWidget* Box = MainHudWidget->WidgetTree->FindWidget(TEXT("W_QuestDetail_VerticalBox")))
	{
		Box->SetVisibility(bHasMaster ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	for (int32 i = 0; i < 5; ++i)
	{
		UTextBlock* Label = Cast<UTextBlock>(MainHudWidget->WidgetTree->FindWidget(FName(*FString::Printf(TEXT("W_Daily_%d"), i + 1))));
		if (!Label) { continue; }
		static const TCHAR* IndexMarks[] = { TEXT("①"), TEXT("②"), TEXT("③"), TEXT("④"), TEXT("⑤") };
		const FString PrefixMark = IndexMarks[FMath::Clamp(i, 0, 4)];
		const FMyBondageLifeQuestEntry& Q = Account->DailyQuests.IsValidIndex(i) ? Account->DailyQuests[i] : FMyBondageLifeQuestEntry();
		Label->SetText(FText::FromString(Q.IsValid()
			? FString::Printf(TEXT("%s%s：%s（%d/%d）（%s）"), *PrefixMark, *Q.Name, *Q.Description, Q.Progress, Q.Times, Q.bCompleted ? TEXT("已完成") : TEXT("未完成"))
			: PrefixMark + FString(TEXT("暂时没有该日常任务"))));
		Label->SetColorAndOpacity(FSlateColor(Q.IsValid()
			? (Q.bCompleted ? FLinearColor(0.62f, 1.0f, 0.62f, 1.0f) : FLinearColor(1.0f, 1.0f, 1.0f, 1.0f))
			: FLinearColor(1.0f, 1.0f, 1.0f, 0.5f)));
	}

	if (UTextBlock* WeeklyLabel = Cast<UTextBlock>(MainHudWidget->WidgetTree->FindWidget(TEXT("W_Weekly"))))
	{
		const FMyBondageLifeQuestEntry& Q = Account->WeeklyQuest;
		WeeklyLabel->SetColorAndOpacity(FSlateColor(Q.IsValid() ? (Q.bCompleted ? FLinearColor(0.62f, 1.0f, 0.62f, 1.0f) : FLinearColor(1.0f, 1.0f, 1.0f, 1.0f)) : FLinearColor(1.0f, 1.0f, 1.0f, 0.5f)));
		WeeklyLabel->SetText(FText::FromString(Q.IsValid()
			? FString::Printf(TEXT("%s：%s（%d/%d）（%s）"), *Q.Name, *Q.Description, Q.Progress, Q.Times, Q.bCompleted ? TEXT("已完成") : TEXT("未完成"))
			: FString(TEXT("暂时没有该周常任务"))));
	}
}

void AMyBondageLifePlayerController::RefreshQuestPanel()
{
	if (!QuestPanelWidget || !QuestPanelWidget->WidgetTree) { return; }
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account) { return; }

	const bool bHasMaster = Account->bHasQuestMaster;
	if (UWidget* Tip = QuestPanelWidget->WidgetTree->FindWidget(TEXT("W_NoneQuestTip")))
	{
		Tip->SetVisibility(bHasMaster ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
	if (UWidget* Box = QuestPanelWidget->WidgetTree->FindWidget(TEXT("W_QuestDetail_VerticalBox")))
	{
		Box->SetVisibility(bHasMaster ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	for (int32 i = 0; i < 5; ++i)
	{
		UTextBlock* Label = Cast<UTextBlock>(QuestPanelWidget->WidgetTree->FindWidget(FName(*FString::Printf(TEXT("W_Daily_%d"), i + 1))));
		if (!Label) { continue; }
		const FMyBondageLifeQuestEntry& Q = Account->DailyQuests.IsValidIndex(i) ? Account->DailyQuests[i] : FMyBondageLifeQuestEntry();
		Label->SetText(FText::FromString(Q.IsValid()
			? FString::Printf(TEXT("%s：%s（%d/%d）（%s）"), *Q.Name, *Q.Description, Q.Progress, Q.Times, Q.bCompleted ? TEXT("已完成") : TEXT("未完成"))
			: FString(TEXT("暂时没有该日常任务"))));
	}

	if (UTextBlock* WeeklyLabel = Cast<UTextBlock>(QuestPanelWidget->WidgetTree->FindWidget(TEXT("W_Weekly"))))
	{
		const FMyBondageLifeQuestEntry& Q = Account->WeeklyQuest;
		WeeklyLabel->SetColorAndOpacity(FSlateColor(Q.IsValid() ? (Q.bCompleted ? FLinearColor(0.62f, 1.0f, 0.62f, 1.0f) : FLinearColor(1.0f, 1.0f, 1.0f, 1.0f)) : FLinearColor(1.0f, 1.0f, 1.0f, 0.5f)));
		WeeklyLabel->SetText(FText::FromString(Q.IsValid()
			? FString::Printf(TEXT("%s：%s（%d/%d）（%s）"), *Q.Name, *Q.Description, Q.Progress, Q.Times, Q.bCompleted ? TEXT("已完成") : TEXT("未完成"))
			: FString(TEXT("暂时没有该周常任务"))));
	}
}

void AMyBondageLifePlayerController::UpdateQuestRemainTime()
{
	if (!MainHudWidget || !MainHudWidget->WidgetTree) { return; }
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account) { return; }
	UTextBlock* Label = Cast<UTextBlock>(MainHudWidget->WidgetTree->FindWidget(TEXT("W_RemainTime")));
	if (!Label) { return; }

	Account->QuestRemainSeconds = FMath::Max(0, Account->QuestRemainSeconds - 1);
	const int32 Hours = Account->QuestRemainSeconds / 3600;
	const int32 Minutes = (Account->QuestRemainSeconds % 3600) / 60;
	Label->SetText(FText::FromString(FString::Printf(TEXT("下一次刷新时间：%02d:%02d"), Hours, Minutes)));

	if (QuestPanelWidget && QuestPanelWidget->WidgetTree)
	{
		if (UTextBlock* PanelLabel = Cast<UTextBlock>(QuestPanelWidget->WidgetTree->FindWidget(TEXT("W_RemainTime"))))
		{
			PanelLabel->SetText(FText::FromString(FString::Printf(TEXT("下一次刷新时间：%02d:%02d"), Hours, Minutes)));
		}
	}

}
// 导出任务定义：mbl.dump_quests
static FAutoConsoleCommand GDumpQuestsCommand(
	TEXT("mbl.dump_quests"),
	TEXT("Export DT_Quest definitions to Saved/Quests.json"),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		FMyBondageLifeQuestCatalog::Refresh();
		TArray<FString> Entries;
		for (const FMyBondageLifeQuestDef& Q : FMyBondageLifeQuestCatalog::GetItems())
		{
			Entries.Add(FString::Printf(TEXT("{\"id\":\"%s\",\"questString\":\"%s\",\"name\":\"%s\",\"description\":\"%s\",\"times\":%d,\"daily\":%s,\"rewardMoney\":%d}"),
				*Q.Id.ToString(), *Q.QuestString,
				*Q.Name.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")),
				*Q.Description.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")),
				Q.Times, Q.bDaily ? TEXT("true") : TEXT("false"), Q.RewardMoney));
		}
		const FString Json = FString::Printf(TEXT("{\"items\":[%s]}"), *FString::Join(Entries, TEXT(",")));
		const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Quests.json"));
		const bool bOk = FFileHelper::SaveStringToFile(Json, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogMyBondageLife, Log, TEXT("Quest: dump %d defs -> %s (%s)"), Entries.Num(), *Path, bOk ? TEXT("ok") : TEXT("failed"));
	}));

// ---------------------------------------------------------------------------
// 任务面板：奴隶列表
// ---------------------------------------------------------------------------
void UMyBondageLifeQuestSlaveProxy::HandleClicked()
{
	if (Owner)
	{
		Owner->SelectQuestSlave(SlaveAccount, SlaveName);
	}
}

void AMyBondageLifePlayerController::RefreshQuestSlaveList()
{
	if (!QuestPanelWidget || !QuestPanelWidget->WidgetTree) { return; }

	UPanelWidget* SlaveList = Cast<UPanelWidget>(QuestPanelWidget->WidgetTree->FindWidget(TEXT("M_SlaveList")));
	if (!SlaveList) { UE_LOG(LogMyBondageLife, Warning, TEXT("Quest: M_SlaveList not found")); return; }

	// 契约数据可能是异步的：先拉一次，回来后 OnContractsChanged 会再次重建。


	// 初次打开：先清空容器。
	SlaveList->ClearChildren();
	QuestSlaveProxies.Reset();

	UClass* ButtonClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_QuestSlaveBtn.WBP_QuestSlaveBtn_C"));
	if (!ButtonClass)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Quest: WBP_QuestSlaveBtn not found"));
		return;
	}

	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account) { return; }

	for (const FMyBondageLifeContractInfo& Contract : Account->GetContractsAsMaster())
	{
		UUserWidget* Entry = CreateWidget<UUserWidget>(this, ButtonClass);
		if (!Entry || !Entry->WidgetTree) { continue; }

		if (UTextBlock* NameText = Cast<UTextBlock>(Entry->WidgetTree->FindWidget(TEXT("W_Name"))))
		{
			NameText->SetText(FText::FromString(Contract.PeerCharacterName.IsEmpty() ? Contract.PeerAccount : Contract.PeerCharacterName));
		}

		if (UButton* ClickButton = Cast<UButton>(Entry->WidgetTree->FindWidget(TEXT("W_SlaveBtn"))))
		{
			UMyBondageLifeQuestSlaveProxy* Proxy = NewObject<UMyBondageLifeQuestSlaveProxy>(this);
			Proxy->Owner = this;
			Proxy->SlaveAccount = Contract.PeerAccount;
			Proxy->SlaveName = Contract.PeerCharacterName;
			QuestSlaveProxies.Add(Proxy);
			ClickButton->OnClicked.AddUniqueDynamic(Proxy, &UMyBondageLifeQuestSlaveProxy::HandleClicked);
		}

		if (UVerticalBoxSlot* Slot = Cast<UVerticalBoxSlot>(SlaveList->AddChild(Entry)))
		{
			Slot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 20.0f));
		}
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Quest: slave list built, %d entries"), QuestSlaveProxies.Num());
}

void AMyBondageLifePlayerController::SelectQuestSlave(const FString& SlaveAccount, const FString& SlaveName)
{
	if (!QuestPanelWidget || !QuestPanelWidget->WidgetTree) { return; }

	if (UWidget* Details = QuestPanelWidget->WidgetTree->FindWidget(TEXT("M_DetailsPanel")))
	{
		Details->SetVisibility(ESlateVisibility::Visible);
	}
	if (UWidget* Tip = QuestPanelWidget->WidgetTree->FindWidget(TEXT("M_SlavePanelTip")))
	{
		Tip->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (UTextBlock* InfoName = Cast<UTextBlock>(QuestPanelWidget->WidgetTree->FindWidget(TEXT("M_SlaveInfoName"))))
	{
		InfoName->SetText(FText::FromString(SlaveName.IsEmpty() ? SlaveAccount : SlaveName));
	}

	CurrentQuestSlaveAccount = SlaveAccount;
	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->RequestSlaveQuests(SlaveAccount);
	}

	UE_LOG(LogMyBondageLife, Log, TEXT("Quest: selected slave %s"), *SlaveAccount);
}

void AMyBondageLifePlayerController::RefreshSlaveQuestDetails()
{
	if (!QuestPanelWidget || !QuestPanelWidget->WidgetTree) { return; }
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account) { return; }

	auto ApplySlot = [this](const FMyBondageLifeQuestEntry& Q, const TCHAR* TextName, const TCHAR* RewardName,
		const TCHAR* AddBtnName, const TCHAR* AddLabelName, const TCHAR* RemoveBtnName, const TCHAR* RemoveLabelName)
	{
		const bool bHas = Q.IsValid();
		if (UTextBlock* TextLabel = Cast<UTextBlock>(QuestPanelWidget->WidgetTree->FindWidget(FName(TextName))))
		{
			TextLabel->SetText(FText::FromString(bHas
				? FString::Printf(TEXT("%s：%s（%d/%d）（%s）"), *Q.Name, *Q.Description, Q.Progress, Q.Times, Q.bCompleted ? TEXT("已完成") : TEXT("未完成"))
				: FString(TEXT("暂无任务"))));
		}
		if (UTextBlock* Reward = Cast<UTextBlock>(QuestPanelWidget->WidgetTree->FindWidget(FName(RewardName))))
		{
			Reward->SetText(FText::FromString(bHas ? FString::Printf(TEXT("￥%d"), Q.RewardMoney) : FString()));
		}
		if (UButton* AddButton = Cast<UButton>(QuestPanelWidget->WidgetTree->FindWidget(FName(AddBtnName))))
		{
			AddButton->SetIsEnabled(!bHas || !Q.bCompleted);
		}
		if (UTextBlock* AddLabel = Cast<UTextBlock>(QuestPanelWidget->WidgetTree->FindWidget(FName(AddLabelName))))
		{
			AddLabel->SetText(FText::FromString(bHas ? TEXT("切换任务") : TEXT("添加任务")));
			UE_LOG(LogMyBondageLife, Log, TEXT("Quest: label %s -> %s (has=%d)"), AddLabelName, bHas ? TEXT("切换") : TEXT("添加"), bHas ? 1 : 0);
		}
		else
		{
			UE_LOG(LogMyBondageLife, Warning, TEXT("Quest: label %s MISSING"), AddLabelName);
		}
		if (UButton* RemoveButton = Cast<UButton>(QuestPanelWidget->WidgetTree->FindWidget(FName(RemoveBtnName))))
		{
			RemoveButton->SetIsEnabled(bHas && !Q.bCompleted);
		}
		if (UTextBlock* RemoveLabel = Cast<UTextBlock>(QuestPanelWidget->WidgetTree->FindWidget(FName(RemoveLabelName))))
		{
			RemoveLabel->SetText(FText::FromString(TEXT("删除任务")));
		}
	};

	for (int32 i = 0; i < 5; ++i)
	{
		const FMyBondageLifeQuestEntry& Q = Account->SlaveDailyQuests.IsValidIndex(i) ? Account->SlaveDailyQuests[i] : FMyBondageLifeQuestEntry();
		ApplySlot(Q,
			*FString::Printf(TEXT("W_Daily_TA_%d"), i + 1), *FString::Printf(TEXT("W_RewardGold_%d"), i + 1),
			*FString::Printf(TEXT("W_AddQuest_TA_%d"), i + 1), *FString::Printf(TEXT("W_AddQuestLabel_%d"), i + 1),
			*FString::Printf(TEXT("W_RemoveQuest_TA_%d"), i + 1), *FString::Printf(TEXT("W_RemoveQuestLabel_%d"), i + 1));
	}
	ApplySlot(Account->SlaveWeeklyQuest, TEXT("W_Weekly_TA"), TEXT("W_RewardGold_Weekly"),
		TEXT("W_AddQuest_TA_Weekly"), TEXT("W_AddQuestLabel_Weekly"),
		TEXT("W_RemoveQuest_TA_Weekly"), TEXT("W_RemoveQuestLabel_Weekly"));
}

void UMyBondageLifeQuestRowProxy::HandleClicked()
{
	if (Owner) { Owner->AcceptQuestRow(this); }
}

void UMyBondageLifeQuestSlotProxy::HandleClicked()
{
	if (Owner) { Owner->HandleQuestSlotButton(SlotType, SlotIndex, bRemove); }
}

void AMyBondageLifePlayerController::BindQuestSlotButtons()
{
	if (!QuestPanelWidget || !QuestPanelWidget->WidgetTree) { return; }

	auto BindOne = [this](const FString& BtnName, const FString& SlotType, int32 Index, bool bRemove)
	{
		if (UButton* Btn = Cast<UButton>(QuestPanelWidget->WidgetTree->FindWidget(FName(*BtnName))))
		{
			UMyBondageLifeQuestSlotProxy* Proxy = NewObject<UMyBondageLifeQuestSlotProxy>(this);
			Proxy->Owner = this;
			Proxy->SlotType = SlotType;
			Proxy->SlotIndex = Index;
			Proxy->bRemove = bRemove;
			QuestSlotProxies.Add(Proxy);
			Btn->OnClicked.AddUniqueDynamic(Proxy, &UMyBondageLifeQuestSlotProxy::HandleClicked);
		}
	};

	for (int32 i = 1; i <= 5; ++i)
	{
		BindOne(FString::Printf(TEXT("W_AddQuest_TA_%d"), i), TEXT("daily"), i, false);
		BindOne(FString::Printf(TEXT("W_RemoveQuest_TA_%d"), i), TEXT("daily"), i, true);
	}
	BindOne(TEXT("W_AddQuest_TA_Weekly"), TEXT("weekly"), 1, false);
	BindOne(TEXT("W_RemoveQuest_TA_Weekly"), TEXT("weekly"), 1, true);
}

void AMyBondageLifePlayerController::OpenAddQuestPanel(const FString& SlotType, int32 SlotIndex)
{
	AddQuestSlotType = SlotType;
	AddQuestSlotIndex = SlotIndex;

	if (!AddQuestPanelWidget)
	{
		UClass* PanelClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_AddQuestPanel.WBP_AddQuestPanel_C"));
		if (!PanelClass)
		{
			UE_LOG(LogMyBondageLife, Warning, TEXT("Quest: WBP_AddQuestPanel not found"));
			return;
		}
		AddQuestPanelWidget = CreateWidget<UUserWidget>(this, PanelClass);
		if (!AddQuestPanelWidget) { return; }
		AddQuestPanelWidget->AddToViewport(70);
		if (UButton* CloseBtn = Cast<UButton>(AddQuestPanelWidget->WidgetTree->FindWidget(TEXT("W_Close"))))
		{
			UVerticalBox* Dummy = nullptr; (void)Dummy;
			CloseBtn->OnClicked.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleAddQuestCloseClicked);
		}
	}

	AddQuestPanelWidget->SetVisibility(ESlateVisibility::Visible);
	RefreshAddQuestRows();
}

void AMyBondageLifePlayerController::RefreshAddQuestRows()
{
	if (!AddQuestPanelWidget || !AddQuestPanelWidget->WidgetTree) { return; }
	UVerticalBox* Box = Cast<UVerticalBox>(AddQuestPanelWidget->WidgetTree->FindWidget(TEXT("M_QuestVerticalBox")));
	if (!Box)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Quest: M_QuestVerticalBox not found"));
		return;
	}

	Box->ClearChildren();
	AddQuestRowProxies.Reset();

	UClass* RowClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_AddQuestRow.WBP_AddQuestRow_C"));
	if (!RowClass)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("Quest: WBP_AddQuestRow not found"));
		return;
	}

	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;

	const bool bWantDaily = AddQuestSlotType != TEXT("weekly");
	TSet<FString> UsedIds;
	if (Account)
	{
		for (const FMyBondageLifeQuestEntry& Entry : Account->SlaveDailyQuests)
		{
			if (Entry.IsValid()) { UsedIds.Add(Entry.QuestId); }
		}
		if (Account->SlaveWeeklyQuest.IsValid()) { UsedIds.Add(Account->SlaveWeeklyQuest.QuestId); }
	}

	for (const FMyBondageLifeQuestDef& Def : FMyBondageLifeQuestCatalog::GetItems())
	{
		if (Def.bDaily != bWantDaily) { continue; }

		UUserWidget* Row = CreateWidget<UUserWidget>(this, RowClass);
		if (!Row || !Row->WidgetTree) { continue; }

		if (UTextBlock* Info = Cast<UTextBlock>(Row->WidgetTree->FindWidget(TEXT("W_QuestInfo"))))
		{
			Info->SetText(FText::FromString(FString::Printf(TEXT("%s：%s"), *Def.Name, *Def.Description)));
		}
		if (UTextBlock* Reward = Cast<UTextBlock>(Row->WidgetTree->FindWidget(TEXT("W_Reward"))))
		{
			Reward->SetText(FText::FromString(FString::Printf(TEXT("￥%d"), Def.RewardMoney)));
		}

		const bool bSlotHasQuest = bWantDaily
			? (Account && Account->SlaveDailyQuests.IsValidIndex(AddQuestSlotIndex - 1) && Account->SlaveDailyQuests[AddQuestSlotIndex - 1].IsValid())
			: (Account && Account->SlaveWeeklyQuest.IsValid());
		UButton* AcceptBtn = Cast<UButton>(Row->WidgetTree->FindWidget(TEXT("W_Accept")));
		UTextBlock* AcceptLabel = Cast<UTextBlock>(Row->WidgetTree->FindWidget(TEXT("W_Accept_Label")));
		if (!AcceptBtn || !AcceptLabel)
		{
			TArray<UWidget*> AllWidgets;
			Row->WidgetTree->GetAllWidgets(AllWidgets);
			for (UWidget* Candidate : AllWidgets)
			{
				if (!AcceptBtn) { AcceptBtn = Cast<UButton>(Candidate); }
				if (!AcceptLabel)
				{
					if (UTextBlock* CandidateText = Cast<UTextBlock>(Candidate))
					{
						if (CandidateText->GetText().ToString().Contains(TEXT("切换")) || CandidateText->GetText().ToString().Contains(TEXT("添加")))
						{
							AcceptLabel = CandidateText;
						}
					}
				}
			}
		}
		UE_LOG(LogMyBondageLife, Log, TEXT("Quest: row %s accept=%s label=%s"), *Def.Id.ToString(), AcceptBtn ? *AcceptBtn->GetClass()->GetName() : TEXT("MISSING"), AcceptLabel ? TEXT("ok") : TEXT("MISSING"));
		if (Def.Id.ToString() == FMyBondageLifeQuestCatalog::GetItems()[0].Id.ToString())
		{
			TArray<UWidget*> AllWidgets;
			Row->WidgetTree->GetAllWidgets(AllWidgets);
			for (UWidget* W : AllWidgets)
			{
				UE_LOG(LogMyBondageLife, Log, TEXT("Quest RowWidgets: %s (%s) vis=%d enabled=%d"), *W->GetName(), *W->GetClass()->GetName(), static_cast<int32>(W->GetVisibility()), W->GetIsEnabled() ? 1 : 0);
			}
		}
		const bool bUsed = UsedIds.Contains(Def.Id.ToString());
		if (UButton* Accept = Cast<UButton>(Row->WidgetTree->FindWidget(TEXT("W_Accept"))))
		{
			Accept->SetIsEnabled(!bUsed);
			Accept->SetVisibility(ESlateVisibility::Visible);
			if (!bUsed)
			{
				UMyBondageLifeQuestRowProxy* Proxy = NewObject<UMyBondageLifeQuestRowProxy>(this);
				Proxy->Owner = this;
				Proxy->QuestId = Def.Id.ToString();
				Proxy->SlotType = AddQuestSlotType;
				Proxy->SlotIndex = AddQuestSlotIndex;
				AddQuestRowProxies.Add(Proxy);
				Accept->OnClicked.AddUniqueDynamic(Proxy, &UMyBondageLifeQuestRowProxy::HandleClicked);
			}
		}
		if (UTextBlock* Label = Cast<UTextBlock>(Row->WidgetTree->FindWidget(TEXT("W_Accept_Label"))))
		{
			Label->SetText(FText::FromString(bUsed ? TEXT("已存在") : (bSlotHasQuest ? TEXT("切换") : TEXT("添加"))));
		}

		if (UVerticalBoxSlot* Slot = Box->AddChildToVerticalBox(Row))
		{
			Slot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
		}
	}
}

void AMyBondageLifePlayerController::AcceptQuestRow(UMyBondageLifeQuestRowProxy* Proxy)
{
	if (!Proxy || CurrentQuestSlaveAccount.IsEmpty()) { return; }
	if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
	{
		Account->AssignSlaveQuest(CurrentQuestSlaveAccount, Proxy->SlotType, Proxy->SlotIndex, Proxy->QuestId);
	}
	if (AddQuestPanelWidget) { AddQuestPanelWidget->SetVisibility(ESlateVisibility::Collapsed); }
}

void AMyBondageLifePlayerController::HandleQuestSlotButton(const FString& SlotType, int32 SlotIndex, bool bRemove)
{
	if (bRemove)
	{
		UE_LOG(LogMyBondageLife, Log, TEXT("Quest: remove slot %s/%d"), *SlotType, SlotIndex);
		if (UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
			? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr)
		{
			Account->RemoveSlaveQuest(CurrentQuestSlaveAccount, SlotType, SlotIndex);
		}
		return;
	}
	OpenAddQuestPanel(SlotType, SlotIndex);
}
void AMyBondageLifePlayerController::HandleAddQuestCloseClicked()
{
	if (AddQuestPanelWidget) { AddQuestPanelWidget->SetVisibility(ESlateVisibility::Collapsed); }
}
void AMyBondageLifePlayerController::ToggleQuestOverlay()
{
	bQuestOverlayManuallyToggled = true;
	SetQuestOverlayVisibility(!bQuestOverlayVisible);
	UE_LOG(LogMyBondageLife, Log, TEXT("Quest: overlay %s"), bQuestOverlayVisible ? TEXT("on") : TEXT("off"));
}

void AMyBondageLifePlayerController::SetQuestOverlayVisibility(bool bVisible)
{
	bQuestOverlayVisible = bVisible;
	if (MainHudWidget && MainHudWidget->WidgetTree)
	{
		if (UWidget* Overlay = MainHudWidget->WidgetTree->FindWidget(TEXT("W_QuestOverlay")))
		{
			Overlay->SetVisibility(bQuestOverlayVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		}
		if (UWidget* Small = MainHudWidget->WidgetTree->FindWidget(TEXT("W_QuestOverlaySmall")))
		{
			Small->SetVisibility(bQuestOverlayVisible ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		}
	}
}

static FAutoConsoleCommandWithWorldAndArgs GReloadHair(
	TEXT("mbl.reload_hair"),
	TEXT("Re-read DT_Hair and re-apply the current hair style (after editing the table)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		FMyBondageLifeHairCatalog::Refresh();
		UE_LOG(LogMyBondageLife, Log, TEXT("Hair: catalog reloaded (%d styles)."), FMyBondageLifeHairCatalog::GetStyleCount());
		if (World)
		{
			for (TActorIterator<AMyBondageLifeCharacter> It(World); It; ++It)
			{
				It->ApplyHairStyle();
			}
		}
	}));

void AMyBondageLifePlayerController::UpdateBgmProximity()
{
	if (!IsLocalPlayerController()) { return; }
	// 登录界面 / 没有主 HUD 时不做任何事。
	if (!MainHudWidget || !GetPawn())
	{
		if (BgmHintWidget) { BgmHintWidget->SetVisibility(ESlateVisibility::Collapsed); }
		return;
	}

	if (!bBgmInitDone && GetGameInstance())
	{
		UMyBondageLifeAccountSubsystem* Acc = GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>();
		const UMyBondageLifeSessionSubsystem* Session = GetGameInstance()->GetSubsystem<UMyBondageLifeSessionSubsystem>();
		if (Acc && !Acc->GetAccountName().IsEmpty() && Acc->GetLastBgmId() > 0)
		{
			const int32 SavedBgmId = FMyBondageLifeBgmCatalog::ClampId(Acc->GetLastBgmId());
			if (HasAuthority())
			{
				bBgmInitDone = true;
				for (TActorIterator<AMyBondageLifeRoomBgmActor> It(GetWorld()); It; ++It)
				{
					It->CurrentBgmId = SavedBgmId;
					It->MulticastSetBgm(SavedBgmId);
				}
			}
			else if (Session && Session->IsDedicatedRoomOwner())
			{
				// On a dedicated server the local AccountSubsystem belongs to no one:
				// the host client is the only place that has its saved lastBgmId.
				bBgmInitDone = true;
				ServerSetRoomBgm(SavedBgmId);
				UE_LOG(LogMyBondageLife, Log, TEXT("BGM: dedicated host applied saved BGM %d."), SavedBgmId);
			}
		}
	}

	if (BgmPanel.IsValid() && WasInputKeyJustPressed(EKeys::Escape))
	{
		CloseBgmPanel();
	}

	AMyBondageLifeRoomBgmActor* Near = FindNearestBgmActor();
	NearBgmActor = Near;

	AMyBondageLifeRoomBgmActor* HudActor = Near;
	if (!HudActor && GetWorld())
	{
		for (TActorIterator<AMyBondageLifeRoomBgmActor> It(GetWorld()); It; ++It) { HudActor = *It; break; }
	}

	if (!RoomBgmText.IsValid() && MainHudWidget && MainHudWidget->WidgetTree)
	{
		RoomBgmText = Cast<UTextBlock>(MainHudWidget->WidgetTree->FindWidget(TEXT("W_RoomBGM_Text")));
	}
	if (RoomBgmText.IsValid())
	{
		const int32 BgmId = HudActor ? HudActor->GetCurrentBgmId() : 0;
		const FString Name = BgmId > 0 ? FMyBondageLifeBgmCatalog::GetDisplayName(BgmId) : FString();
		const FString Line = Name.IsEmpty()
			? FString(TEXT("\u6B63\u5728\u64AD\u653E\u7684\u97F3\u4E50\uFF1A"))
			: FString::Printf(TEXT("\u6B63\u5728\u64AD\u653E\u7684\u97F3\u4E50\uFF1A%s"), *Name);
		if (RoomBgmText->GetText().ToString() != Line) { RoomBgmText->SetText(FText::FromString(Line)); }
	}

	if (!BgmHintWidget)
	{
		UClass* HintClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_SitHint.WBP_SitHint_C"));
		if (!HintClass) { HintClass = UMyBondageLifeSitHintWidget::StaticClass(); }
		BgmHintWidget = CreateWidget<UMyBondageLifeSitHintWidget>(this, HintClass);
		if (BgmHintWidget) { BgmHintWidget->AddToViewport(41); }
	}
	if (BgmHintWidget)
	{
		const bool bNearLight = FindNearestRoomLightActor() != nullptr;
		const bool bCanManage = (Near || bNearLight) && CanManageRoom();
		BgmHintWidget->SetHintText(bNearLight
			? (bCanManage ? TEXT("按[R]修改房间灯光亮度") : TEXT("无权修改房间灯光"))
			: (bCanManage ? TEXT("按[R]更改房间音乐") : TEXT("无法更改BGM")));
		const bool bShowHint = (Near || bNearLight) && !BgmPanel.IsValid() && !RoomLightPanel.IsValid();
		BgmHintWidget->SetVisibility(bShowHint ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

bool AMyBondageLifePlayerController::TryOpenBgmPanel()
{
	if (!MainHudWidget) { return false; }
	if (!GetWorld() || !GetWorld()->IsGameWorld()) { return false; }
	if (!NearBgmActor.IsValid()) { NearBgmActor = FindNearestBgmActor(); }
	if (!NearBgmActor.IsValid() || BgmPanel.IsValid()) { return BgmPanel.IsValid(); }
	if (!CanManageRoom()) { return true; }

	UClass* PanelClass = LoadClass<UMyBondageLifeBgmListWidget>(nullptr, TEXT("/Game/UI/WBP_BGMList.WBP_BGMList_C"));
	if (!PanelClass)
	{
		IAssetRegistry& Registry = FAssetRegistryModule::GetRegistry();
		TArray<FAssetData> Assets;
		Registry.GetAssetsByClass(UBlueprint::StaticClass()->GetClassPathName(), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			if (Asset.AssetName == FName(TEXT("WBP_BGMList")))
			{
				PanelClass = LoadClass<UMyBondageLifeBgmListWidget>(nullptr, *(Asset.GetObjectPathString() + TEXT("_C")));
				if (PanelClass) { break; }
			}
		}
	}
	if (!PanelClass) { PanelClass = UMyBondageLifeBgmListWidget::StaticClass(); }

	BgmPanel = CreateWidget<UMyBondageLifeBgmListWidget>(this, PanelClass);
	if (!BgmPanel.IsValid()) { return false; }

	BgmPanel.Get()->ClearFlags(RF_Transactional);
	BgmPanel.Get()->SetFlags(RF_Transient);
	BgmPanel.Get()->OnPanelClosed.AddUniqueDynamic(this, &AMyBondageLifePlayerController::CloseBgmPanel);
	BgmPanel.Get()->OnBgmChosen.AddUniqueDynamic(this, &AMyBondageLifePlayerController::HandleBgmChosen);
	BgmPanel.Get()->AddToViewport(60);
	BgmPanel.Get()->OpenForBgm(NearBgmActor->GetCurrentBgmId());
	SetGameplayInputBlocked(true);
	SetMenuInputMode(true);
	FInputModeUIOnly UiMode;
	UiMode.SetWidgetToFocus(BgmPanel.Get()->TakeWidget());
	UiMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(UiMode);
	bShowMouseCursor = true;
	return true;
}

void AMyBondageLifePlayerController::HandleBgmChosen(int32 BgmId)
{
	ServerSetRoomBgm(BgmId);
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UMyBondageLifeAccountSubsystem* Account = GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>())
		{
			Account->RequestUpdateRoomBgm(BgmId);
		}
	}
}
AMyBondageLifeRoomBgmActor* AMyBondageLifePlayerController::FindNearestBgmActor() const
{
	APawn* MyPawn = GetPawn();
	if (!MyPawn || !GetWorld()) { return nullptr; }

	AMyBondageLifeRoomBgmActor* Best = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
	for (TActorIterator<AMyBondageLifeRoomBgmActor> It(GetWorld()); It; ++It)
	{
		AMyBondageLifeRoomBgmActor* Candidate = *It;
		if (!Candidate) { continue; }
		const float Distance = FVector::Dist(MyPawn->GetActorLocation(), Candidate->GetInteractionLocation());
		if (Distance <= Candidate->GetInteractionRange() && Distance < BestDistance)
		{
			Best = Candidate;
			BestDistance = Distance;
		}
	}
	return Best;
}
bool AMyBondageLifePlayerController::CanManageRoom() const
{
	UGameInstance* GameInstance = GetGameInstance();
	const UMyBondageLifeAccountSubsystem* Account = GameInstance ? GameInstance->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	const UMyBondageLifeSessionSubsystem* Session = GameInstance ? GameInstance->GetSubsystem<UMyBondageLifeSessionSubsystem>() : nullptr;
	if (!Account || !Session) { return false; }
	if (Session->IsHosting()) { return true; }

	const FString Me = Account->GetAccountName();
	const FString Host = Session->GetRoomHostAccount();
	if (!Host.IsEmpty() && Me.Equals(Host, ESearchCase::IgnoreCase)) { return true; }

	TArray<FString> Admins;
	Session->GetRoomAdminsCsv().ParseIntoArray(Admins, TEXT(","), true);
	for (FString Admin : Admins)
	{
		Admin.TrimStartAndEndInline();
		if (!Admin.IsEmpty() && (Admin.Equals(Me, ESearchCase::IgnoreCase) || Admin == Account->GetOwnUid())) { return true; }
	}
	return false;
}

void AMyBondageLifePlayerController::CloseBgmPanel()
{
	if (BgmPanel.IsValid())
	{
		BgmPanel.Get()->RemoveFromParent();
		BgmPanel = nullptr;
	}
	SetMenuInputMode(false);
	SetGameplayInputBlocked(false);
}

AMyBondageLifeRoomLightActor* AMyBondageLifePlayerController::FindNearestRoomLightActor() const
{
	if (!GetPawn() || !GetWorld()) { return nullptr; }

	AMyBondageLifeRoomLightActor* Nearest = nullptr;
	double BestDistance = TNumericLimits<double>::Max();
	const FVector Location = GetPawn()->GetActorLocation();
	for (TActorIterator<AMyBondageLifeRoomLightActor> It(GetWorld()); It; ++It)
	{
		const double Distance = FVector::DistSquared(Location, It->GetInteractionLocation());
		if (Distance <= FMath::Square(It->InteractionRange) && Distance < BestDistance)
		{
			Nearest = *It;
			BestDistance = Distance;
		}
	}
	const AMyBondageLifeRoomBgmActor* NearbyBgm = Nearest ? FindNearestBgmActor() : nullptr;
	if (NearbyBgm && FVector::DistSquared(Location, NearbyBgm->GetInteractionLocation()) < BestDistance)
	{
		return nullptr;
	}
	return Nearest;
}

bool AMyBondageLifePlayerController::TryOpenRoomLightPanel()
{
	if (RoomLightPanel.IsValid()) { return true; }
	if (bInFurniture) { return false; }
	if (!IsLocalPlayerController() || !MainHudWidget || !FindNearestRoomLightActor()) { return false; }
	if (!CanManageRoom() || bGameplayInputBlocked || bChatTextInput) { return true; }

	const TSubclassOf<UUserWidget> PanelClass = LoadClass<UUserWidget>(
		nullptr, TEXT("/Game/UI/WBP_RoomLightControl.WBP_RoomLightControl_C"));
	UUserWidget* Panel = PanelClass ? CreateWidget<UUserWidget>(this, PanelClass) : nullptr;
	if (!Panel || !Panel->WidgetTree) { return true; }

	USlider* Upper = Panel->WidgetTree->FindWidget<USlider>(TEXT("W_ControlSlider_UpRoom"));
	USlider* Lower = Panel->WidgetTree->FindWidget<USlider>(TEXT("W_ControlSlider_DownRoom"));
	UButton* Confirm = Panel->WidgetTree->FindWidget<UButton>(TEXT("W_Confirm"));
	UButton* Cancel = Panel->WidgetTree->FindWidget<UButton>(TEXT("W_Cancel"));
	if (!Upper || !Lower || !Confirm || !Cancel)
	{
		UE_LOG(LogMyBondageLife, Warning, TEXT("WBP_RoomLightControl is missing a slider or button"));
		return true;
	}

	if (RoomLightWorld.Get() != GetWorld())
	{
		RoomLightWorld = GetWorld();
		RoomLightLevels = FVector2D(1.0, 1.0);
		RoomLightBaseIntensities.Reset();
	}
	Upper->SetMinValue(0.0f);
	Upper->SetMaxValue(1.0f);
	Lower->SetMinValue(0.0f);
	Lower->SetMaxValue(1.0f);
	Upper->SetValue(RoomLightLevels.X);
	Lower->SetValue(RoomLightLevels.Y);
	Confirm->OnClicked.AddUniqueDynamic(this, &AMyBondageLifePlayerController::ConfirmRoomLight);
	Cancel->OnClicked.AddUniqueDynamic(this, &AMyBondageLifePlayerController::CloseRoomLightPanel);

	RoomLightPanel = Panel;
	Panel->AddToViewport(60);
	SetGameplayInputBlocked(true);
	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(Panel->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	SetInputMode(InputMode);
	SetShowMouseCursor(true);
	return true;
}

void AMyBondageLifePlayerController::ConfirmRoomLight()
{
	UUserWidget* Panel = RoomLightPanel.Get();
	if (!Panel) { return; }
	if (!CanManageRoom() || RoomLightWorld.Get() != GetWorld())
	{
		CloseRoomLightPanel();
		return;
	}

	const USlider* Upper = Panel->WidgetTree->FindWidget<USlider>(TEXT("W_ControlSlider_UpRoom"));
	const USlider* Lower = Panel->WidgetTree->FindWidget<USlider>(TEXT("W_ControlSlider_DownRoom"));
	RoomLightLevels = FVector2D(FMath::Clamp(Upper->GetValue(), 0.0f, 1.0f), FMath::Clamp(Lower->GetValue(), 0.0f, 1.0f));

	// Keep the original intensities so repeated edits always scale the level's authored lighting.
	const FName UpperTag(TEXT("RoomLight_Upper"));
	const FName LowerTag(TEXT("RoomLight_Lower"));
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		TInlineComponentArray<ULightComponentBase*> Lights(*It);
		for (ULightComponentBase* Light : Lights)
		{
			const bool bUpper = Light->ComponentHasTag(UpperTag) || It->ActorHasTag(UpperTag);
			const bool bLower = Light->ComponentHasTag(LowerTag) || It->ActorHasTag(LowerTag);
			if (!bUpper && !bLower) { continue; }
			const float Base = RoomLightBaseIntensities.FindOrAdd(Light, Light->Intensity);
			const float Intensity = Base * FMath::Lerp(0.05f, 1.0f, static_cast<float>(bUpper ? RoomLightLevels.X : RoomLightLevels.Y));
			if (ULightComponent* StandardLight = Cast<ULightComponent>(Light))
			{
				StandardLight->SetIntensity(Intensity);
			}
			else if (USkyLightComponent* Sky = Cast<USkyLightComponent>(Light))
			{
				Sky->SetIntensity(Intensity);
			}
		}
	}
	CloseRoomLightPanel();
}

void AMyBondageLifePlayerController::CloseRoomLightPanel()
{
	if (UUserWidget* Panel = RoomLightPanel.Get())
	{
		RoomLightPanel.Reset();
		Panel->RemoveFromParent();
		SetMenuInputMode(false);
		SetGameplayInputBlocked(false);
	}
}

void AMyBondageLifePlayerController::UpdateCameraManager(float DeltaSeconds)
{
	Super::UpdateCameraManager(DeltaSeconds);
	if (!IsLocalPlayerController() || !PlayerCameraManager || !GetPawn() || RoomLightWorld.Get() != GetWorld())
	{
		return;
	}

	// Blend between floors at the stairs. The view adjustment keeps exposure
	// adaptation and emissive materials from washing out the darkest settings.
	const double UpperWeight = FMath::GetMappedRangeValueClamped(
		FVector2D(-50.0, 50.0), FVector2D(0.0, 1.0), GetPawn()->GetActorLocation().Z);
	const double Level = FMath::Lerp(RoomLightLevels.Y, RoomLightLevels.X, UpperWeight);
	if (Level >= 1.0) { return; }

	const double Gain = FMath::Lerp(0.10, 1.0, FMath::Sqrt(Level));
	FPostProcessSettings DimRoom;
	DimRoom.bOverride_ColorGain = true;
	DimRoom.ColorGain = FVector4(Gain, Gain, Gain, 1.0);
	PlayerCameraManager->AddCachedPPBlend(DimRoom, 1.0f, VTBlendOrder_Override);
}

void AMyBondageLifePlayerController::ServerSetRoomBgm_Implementation(int32 BgmId)
{
	if (!GetWorld()) { return; }
	for (TActorIterator<AMyBondageLifeRoomBgmActor> It(GetWorld()); It; ++It)
	{
		AMyBondageLifeRoomBgmActor* Actor = *It;
		if (!Actor) { continue; }
		const int32 Clamped = FMyBondageLifeBgmCatalog::ClampId(BgmId);
		Actor->CurrentBgmId = Clamped;
		Actor->MulticastSetBgm(Clamped);
	}
}

void AMyBondageLifePlayerController::ClearOutlineMarks()
{
	for (const TPair<TWeakObjectPtr<UMeshComponent>, TObjectPtr<UMaterialInterface>>& Entry : OutlinePrevOverlays)
	{
		if (UMeshComponent* Comp = Entry.Key.Get())
		{
			Comp->SetOverlayMaterial(Entry.Value);
		}
	}
	OutlinePrevOverlays.Reset();
	OutlineTargets.Reset();
}

void AMyBondageLifePlayerController::UpdateOutlineTrace()
{
	if (!IsLocalPlayerController() || !GetPawn() || !GetWorld()) { return; }

	AMyBondageLifeCharacter* MyCharacter = Cast<AMyBondageLifeCharacter>(GetPawn());
	const FVector PawnLocation = GetPawn()->GetActorLocation();
	// 用摄像机朝向判断 90° 锥角（不是角色身体朝向）。
	const FVector PawnForward = PlayerCameraManager
		? PlayerCameraManager->GetCameraRotation().Vector()
		: GetPawn()->GetActorForwardVector();

	// 交互中（坐着/被关在任何家具包围盒内）不描边。
	if (MyCharacter && MyCharacter->IsSitting())
	{
		if (OutlineTargets.Num() > 0 || OutlinePrevOverlays.Num() > 0) { ClearOutlineMarks(); }
		return;
	}

	constexpr float MaxDistance = 400.0f;
	constexpr float CosHalfAngle = 0.81915204f; // 70° 锥角（左右各 35°）

	TArray<AActor*> Targets;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Candidate = *It;
		if (!Candidate) { continue; }

		// 统一按 Actor Tag 识别可交互物。
		const bool bInteractable = Candidate->ActorHasTag(TEXT("Interactable"));
		if (!bInteractable) { continue; }

		// 被关在笼子等家具内部：判定为交互中。
		{
			// 任何可交互家具的包围盒包含玩家，都视为交互中（被关在笼子里）。
			FVector Origin, Extent;
			Candidate->GetActorBounds(true, Origin, Extent);
			if (FMath::Abs(PawnLocation.Z - Origin.Z) < Extent.Z
				&& FVector::Dist2D(PawnLocation, Origin) < FMath::Max(Extent.X, Extent.Y))
			{
				if (OutlineTargets.Num() > 0 || OutlinePrevOverlays.Num() > 0) { ClearOutlineMarks(); }
				return;
			}
		}

		const FVector Delta = Candidate->GetActorLocation() - PawnLocation;
		const float Distance = Delta.Size();
		if (Distance > MaxDistance || Distance < 1.0f) { continue; }
		if (FVector::DotProduct(PawnForward, Delta / Distance) < CosHalfAngle) { continue; }
		Targets.Add(Candidate);
	}

	bool bSame = Targets.Num() == OutlineTargets.Num();
	if (bSame)
	{
		for (int32 Index = 0; Index < Targets.Num(); ++Index)
		{
			if (OutlineTargets[Index].Get() != Targets[Index]) { bSame = false; break; }
		}
	}
	if (bSame) { return; }

	ClearOutlineMarks();

	UMaterialInterface* Overlay = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Effects/M_OutlineLight_Inst.M_OutlineLight_Inst"));
	if (!Overlay) { return; }

	for (AActor* Actor : Targets)
	{
		TArray<UPrimitiveComponent*> Comps;
		Actor->GetComponents<UPrimitiveComponent>(Comps);
		for (UPrimitiveComponent* Comp : Comps)
		{
			UMeshComponent* MeshComp = Cast<UMeshComponent>(Comp);
			if (!MeshComp || !MeshComp->IsA<UStaticMeshComponent>()) { continue; }
			// 带 NoOutline Tag 的网格不参与描边（组件或 Actor 上任一位置标记即可）。
			if (MeshComp->ComponentHasTag(TEXT("NoOutline")) || Actor->ActorHasTag(TEXT("NoOutline"))) { continue; }
			OutlinePrevOverlays.Emplace(MeshComp, MeshComp->GetOverlayMaterial());
			MeshComp->SetOverlayMaterial(Overlay);
		}
		OutlineTargets.Add(Actor);
	}
}

bool AMyBondageLifePlayerController::CanEquipRestraintFor(const FString& TargetAccount, FName ItemId)
{
	const FMyBondageLifeRestraintItem* Item = FMyBondageLifeRestraintCatalog::Find(ItemId);
	if (!Item || Item->MustEquipId.IsNone())
	{
		return true;
	}

	const FMyBondageLifeRestraintItem* Required = FMyBondageLifeRestraintCatalog::Find(Item->MustEquipId);
	if (!Required)
	{
		// 前置 Id 在表里查不到：按规则忽略。
		return true;
	}

	AMyBondageLifeCharacter* Target = nullptr;
	if (TargetAccount.IsEmpty())
	{
		Target = Cast<AMyBondageLifeCharacter>(GetPawn());
	}
	else
	{
		for (TActorIterator<AMyBondageLifeCharacter> It(GetWorld()); It; ++It)
		{
			AMyBondageLifeCharacter* Candidate = *It;
			if (!Candidate || Candidate == GetPawn())
			{
				continue;
			}
			const FString CandidateAccount = Candidate->GetAccountName();
			const FString CandidateStateName = Candidate->GetPlayerState()
				? Candidate->GetPlayerState()->GetPlayerName() : FString();
			if (CandidateAccount.Equals(TargetAccount, ESearchCase::IgnoreCase)
				|| CandidateStateName.Equals(TargetAccount, ESearchCase::IgnoreCase))
			{
				Target = Candidate;
				break;
			}
		}
	}

	if (!Target)
	{
		return true;
	}
	if (Target->IsRestraintItemWorn(Item->MustEquipId))
	{
		return true;
	}

	ShowBoardcastText(FString::Printf(TEXT("你必须先穿戴[%s]才能穿戴这件物品"), *Required->Name));
	return false;
}

bool AMyBondageLifePlayerController::CanRemoveRestraintFromSlot(const FString& TargetAccount, int32 Slot)
{
	UMyBondageLifeAccountSubsystem* Account = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	if (!Account)
	{
		return true;
	}

	const bool bOther = !TargetAccount.IsEmpty();
	const FString RemovedId = bOther ? Account->GetViewedRestraint(Slot) : Account->GetEquippedRestraint(Slot);
	if (RemovedId.IsEmpty())
	{
		return true;
	}

	const FName RemovedName(*RemovedId);
	for (int32 OtherSlot = 0; OtherSlot < FMyBondageLifeRestraintCatalog::SlotCount; ++OtherSlot)
	{
		const FString WornId = bOther ? Account->GetViewedRestraint(OtherSlot) : Account->GetEquippedRestraint(OtherSlot);
		if (WornId.IsEmpty())
		{
			continue;
		}
		const FMyBondageLifeRestraintItem* Worn = FMyBondageLifeRestraintCatalog::Find(FName(*WornId));
		if (!Worn || Worn->MustEquipId != RemovedName)
		{
			continue;
		}

		const bool bLocked = bOther
			? Account->GetViewedLock(OtherSlot).LockType > 0
			: Account->HasRestraintLock(OtherSlot);
		if (bLocked)
		{
			ShowBoardcastText(FString::Printf(
				TEXT("正在穿戴[%s]，需要先移除这一件的锁，才能移除该拘束"), *Worn->Name));
			return false;
		}
	}
	return true;
}

void AMyBondageLifePlayerController::ApplyKneelState()
{
	if (!IsLocalPlayerController())
	{
		return;
	}
	const auto* Account = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeAccountSubsystem>() : nullptr;
	auto* ActionPawn = Cast<AMyBondageLifeCharacter>(GetPawn());
	if (!Account || !ActionPawn)
	{
		return;
	}

	const bool bWanted = Account->IsKneelForced();
	ActionPawn->SetRoomActionAnimation(true, bWanted);
	if (bWanted)
	{
		ActionPawn->bBlockMoveInput = true;
	}
	if (bWanted != bKneelApplied)
	{
		bKneelApplied = bWanted;
		SetIgnoreMoveInput(bWanted);
		if (!bWanted)
		{
			ActionPawn->bBlockMoveInput = bTractionFollower || bStruggleActive || bInFurniture || bClimaxLocked;
		}
	}
}
void AMyBondageLifePlayerController::ApplyFurnitureCameraPan(const FVector2D& Axis)
{
	if (!bInFurniture || !IsValid(FurnitureCameraActor) || Axis.IsNearlyZero())
	{
		return;
	}

	const FRotator BaseRotation = FurnitureCameraBaseTransform.Rotator();
	const FVector Forward = FRotationMatrix(BaseRotation).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(BaseRotation).GetUnitAxis(EAxis::Y);

	constexpr float PanStep = 5.0f;   // 每次输入 5cm
	constexpr float PanLimit = 80.0f;
	FVector Offset = FurnitureCameraPanOffset + (Right * Axis.X + Forward * Axis.Y) * PanStep;
	if (Offset.Size() > PanLimit)
	{
		Offset = Offset.GetSafeNormal() * PanLimit;
	}
	FurnitureCameraPanOffset = Offset;
	FurnitureCameraActor->SetActorLocation(FurnitureCameraBaseTransform.GetLocation() + Offset);
}

void AMyBondageLifePlayerController::ApplyFurnitureCameraLook(const FVector2D& Axis)
{
	if (!bInFurniture || !IsValid(FurnitureCameraActor) || Axis.IsNearlyZero())
	{
		return;
	}

	constexpr float LookStep = 2.0f;   // 输入量转角度
	constexpr float LookLimit = 30.0f;
	FRotator Offset = FurnitureCameraLookOffset;
	Offset.Yaw = FMath::Clamp(Offset.Yaw + Axis.X * LookStep, -LookLimit, LookLimit);
	Offset.Pitch = FMath::Clamp(Offset.Pitch - Axis.Y * LookStep, -LookLimit, LookLimit);
	FurnitureCameraLookOffset = Offset;

	const FRotator BaseRotation = FurnitureCameraBaseTransform.Rotator();
	FurnitureCameraActor->SetActorRotation(FRotator(
		FMath::Clamp(BaseRotation.Pitch + Offset.Pitch, -89.0f, 89.0f),
		BaseRotation.Yaw + Offset.Yaw,
		0.0f));
}

void AMyBondageLifePlayerController::ApplyFurnitureCameraZoom(float DeltaFOV)
{
	if (!bInFurniture)
	{
		return;
	}
	ACameraActor* FurnitureCam = Cast<ACameraActor>(FurnitureCameraActor);
	if (!FurnitureCam)
	{
		return;
	}
	UCameraComponent* CameraComp = FurnitureCam->GetCameraComponent();
	if (!CameraComp)
	{
		return;
	}
	const float NewFOV = FMath::Clamp(CameraComp->FieldOfView + DeltaFOV, 30.0f, FurnitureCameraBaseFOV);
	CameraComp->SetFieldOfView(NewFOV);
}

void AMyBondageLifePlayerController::ServerSetFurnitureSound_Implementation(USoundBase* Sound, FVector Location, bool bPlay)
{
	MulticastSetFurnitureSound(Sound, Location, bPlay);
}

void AMyBondageLifePlayerController::MulticastSetFurnitureSound_Implementation(USoundBase* Sound, FVector Location, bool bPlay)
{
	if (!bPlay || !Sound)
	{
		bFurnitureSoundWanted = false;
		if (FurnitureSoundComponent)
		{
			FurnitureSoundComponent->OnAudioFinished.RemoveAll(this);
			FurnitureSoundComponent->Stop();
			FurnitureSoundComponent->DestroyComponent();
			FurnitureSoundComponent = nullptr;
		}
		return;
	}

	if (FurnitureSoundComponent)
	{
		FurnitureSoundComponent->OnAudioFinished.RemoveAll(this);
		FurnitureSoundComponent->Stop();
		FurnitureSoundComponent->DestroyComponent();
		FurnitureSoundComponent = nullptr;
	}

	FurnitureSoundComponent = UGameplayStatics::SpawnSoundAtLocation(
		this, Sound, Location, FRotator::ZeroRotator, 1.0f, 1.0f, 0.0f, nullptr, nullptr, false);
	if (!FurnitureSoundComponent)
	{
		return;
	}

	bFurnitureSoundWanted = true;
	FurnitureSoundComponent->bAutoDestroy = false;
	FurnitureSoundComponent->OnAudioFinished.AddDynamic(this, &AMyBondageLifePlayerController::HandleFurnitureSoundFinished);
	FurnitureSoundComponent->Play();
}

void AMyBondageLifePlayerController::HandleFurnitureSoundFinished()
{
	if (bFurnitureSoundWanted && FurnitureSoundComponent)
	{
		FurnitureSoundComponent->Play();
	}
}
