// Copyright Epic Games, Inc. All Rights Reserved.

#include "MainSceneWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformProcess.h"
#include "MyBondageLifeUIStyle.h"
#include "Network/MyBondageLifeRoomSubsystem.h"
#include "TimerManager.h"

namespace
{
	constexpr TCHAR DedicatedServerDownloadUrl[] = TEXT("https://mega.nz/file/trNzTCIY#58iRmRWxu33aQvnv89_ure_TWwR3_1f5uD182Rn_lUw");
	constexpr TCHAR DedicatedServerChecksumUrl[] = TEXT("https://mega.nz/file/RqVRVLpC#k0X2n_YacaV1UcrJRF7g3FhdTulIN-Djc7itz8b2jb0");
}

UMyBondageLifeRoomSubsystem* UMainSceneWidget::GetRoomService() const
{
	return GetGameInstance() ? GetGameInstance()->GetSubsystem<UMyBondageLifeRoomSubsystem>() : nullptr;
}

void UMainSceneWidget::OpenDedicatedPanel(bool bChooseHosting)
{
	if (!RootCanvas || !GetRoomService()) { return; }
	if (!DedicatedPanel)
	{
		DedicatedPanel = WidgetTree->ConstructWidget<UBorder>();
		DedicatedPanel->SetBrushColor(FLinearColor(0.018f, 0.025f, 0.036f, 0.98f));
		DedicatedPanel->SetHorizontalAlignment(HAlign_Center);
		DedicatedPanel->SetVerticalAlignment(VAlign_Center);
		DedicatedPanel->SetPadding(FMargin(24));
		if (auto* CanvasSlot = RootCanvas->AddChildToCanvas(DedicatedPanel))
		{
			CanvasSlot->SetAnchors(FAnchors(0, 0, 1, 1));
			CanvasSlot->SetOffsets(FMargin(0));
			CanvasSlot->SetZOrder(20);
		}
		auto* Size = WidgetTree->ConstructWidget<USizeBox>();
		Size->SetWidthOverride(580);
		Size->SetMaxDesiredHeight(825);
		DedicatedPanel->SetContent(Size);
		auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
		Size->SetContent(Scroll);
		auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
		Scroll->AddChild(Column);
		auto AddText = [&](const FString& Text, int32 FontSize)
		{
			auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
			Label->SetText(FText::FromString(Text));
			Label->SetAutoWrapText(true);
			Label->SetJustification(ETextJustify::Center);
			FSlateFontInfo Font = Label->GetFont();
			Font.Size = FontSize;
			Font.FontObject = MyBondageLifeUI::LoadUIFont();
			Label->SetFont(Font);
			Column->AddChildToVerticalBox(Label)->SetPadding(FMargin(16, 6, 16, 12));
			return Label;
		};
		AddText(TEXT("我的服务器"), 34);
		DedicatedStatusLabel = AddText(FString(), 21);
		DedicatedMessageLabel = AddText(FString(), 19);
		DedicatedEosButton = CreateMenuButton(Column, TEXT("创建普通 EOS 房间"), 45, true);
		DedicatedEosButton->OnClicked.AddDynamic(this, &ThisClass::HandleExplicitEos);
		DedicatedStartButton = CreateMenuButton(Column, TEXT("进入自建服务器房间"), 45, true);
		DedicatedStartButton->OnClicked.AddDynamic(this, &ThisClass::HandleDedicatedStart);
		DedicatedPairButton = CreateMenuButton(Column, TEXT("生成服务器绑定码"), 45, true);
		DedicatedPairButton->OnClicked.AddDynamic(this, &ThisClass::HandleDedicatedPair);
		DedicatedConfirmButton = CreateMenuButton(Column, TEXT("确认绑定"), 45, true);
		DedicatedConfirmButton->OnClicked.AddDynamic(this, &ThisClass::HandleDedicatedConfirm);
		DedicatedSettingsButton = CreateMenuButton(Column, TEXT("房间信息"), 45, true);
		DedicatedSettingsButton->OnClicked.AddDynamic(this, &ThisClass::HandleDedicatedSettings);
		DedicatedStopButton = CreateMenuButton(Column, TEXT("关闭服务器房间"), 45, true);
		DedicatedStopButton->OnClicked.AddDynamic(this, &ThisClass::HandleDedicatedStop);
		DedicatedUnbindButton = CreateMenuButton(Column, TEXT("解除服务器绑定"), 45, true);
		DedicatedUnbindButton->OnClicked.AddDynamic(this, &ThisClass::HandleDedicatedUnbind);
		DedicatedDownloadButton = CreateMenuButton(Column, TEXT("下载自建服务器包"), 45, true);
		DedicatedDownloadButton->OnClicked.AddDynamic(this, &ThisClass::HandleDedicatedDownload);
		DedicatedChecksumButton = CreateMenuButton(Column, TEXT("下载 SHA256 校验文件"), 45, true);
		DedicatedChecksumButton->OnClicked.AddDynamic(this, &ThisClass::HandleDedicatedChecksumDownload);
		DedicatedInstallHelpButton = CreateMenuButton(Column, TEXT("安装说明"), 45, true);
		DedicatedInstallHelpButton->OnClicked.AddDynamic(this, &ThisClass::HandleDedicatedInstallHelp);
		CreateMenuButton(Column, TEXT("刷新状态"), 45, true)->OnClicked.AddDynamic(this, &ThisClass::HandleDedicatedRefresh);
		CreateMenuButton(Column, TEXT("关闭"), 45, true)->OnClicked.AddDynamic(this, &ThisClass::HandleDedicatedPanelClose);
	}

	bDedicatedChooseHosting = bChooseHosting;
	DedicatedPanel->SetVisibility(ESlateVisibility::Visible);
	DedicatedEosButton->SetVisibility(bChooseHosting ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	DedicatedEosButton->SetIsEnabled(false);
	DedicatedStartButton->SetVisibility(bChooseHosting ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	for (UButton* ManagementButton : { DedicatedPairButton.Get(), DedicatedConfirmButton.Get(), DedicatedSettingsButton.Get(),
		DedicatedStopButton.Get(), DedicatedUnbindButton.Get() })
	{
		ManagementButton->SetVisibility(bChooseHosting ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		ManagementButton->SetIsEnabled(false);
	}
	DedicatedDownloadButton->SetVisibility(bChooseHosting ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	DedicatedChecksumButton->SetVisibility(bChooseHosting ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	DedicatedInstallHelpButton->SetVisibility(bChooseHosting ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	HandleDedicatedInstallHelpClose();
	DedicatedStartButton->SetIsEnabled(false);
	ShowDedicatedMessage(FText::GetEmpty());
	DedicatedStatusLabel->SetText(FText::FromString(TEXT("正在查询服务器状态…")));
	RefreshDedicatedPanel();
}

void UMainSceneWidget::HandleMyServersClicked() { OpenDedicatedPanel(false); }

void UMainSceneWidget::HandleDedicatedPanelClose()
{
	StopDedicatedStatusPolling();
	HandleDedicatedInstallHelpClose();
	if (DedicatedPanel) { DedicatedPanel->SetVisibility(ESlateVisibility::Collapsed); }
}

void UMainSceneWidget::ShowDedicatedMessage(const FText& Message)
{
	if (DedicatedMessageLabel) { DedicatedMessageLabel->SetText(Message); }
}

void UMainSceneWidget::HandleDedicatedRefresh() { RefreshDedicatedPanel(); }

void UMainSceneWidget::RefreshDedicatedPanel()
{
	auto* Rooms = GetRoomService();
	if (!Rooms || bDedicatedRequestPending) { return; }
	if (bDedicatedWaitingForRoom && FPlatformTime::Seconds() >= DedicatedStartDeadline)
	{
		StopDedicatedStatusPolling();
		ShowDedicatedMessage(FText::FromString(TEXT("等待服务器启动超时，请检查设备日志后重试")));
	}
	bDedicatedRequestPending = true;
	Rooms->RequestDedicated(TEXT("mine"), TEXT("GET"), nullptr,
		[WeakThis = TWeakObjectPtr(this)](const FText& Error, const TSharedPtr<FJsonObject>& Result)
		{
			auto* Self = WeakThis.Get();
			if (!Self) { return; }
			Self->bDedicatedRequestPending = false;
			if (!Self->DedicatedPanel || !Self->DedicatedPanel->IsVisible()) { return; }
			if (!Error.IsEmpty() || !Result)
			{
				Self->DedicatedEosButton->SetIsEnabled(Self->bDedicatedChooseHosting);
				Self->ShowDedicatedMessage(Error);
				return;
			}
			Self->ApplyDedicatedStatus(*Result);
		});
}

void UMainSceneWidget::ApplyDedicatedStatus(const FJsonObject& Result)
{
	Result.TryGetStringField(TEXT("roomId"), DedicatedRoomId);
	Result.TryGetStringField(TEXT("bindingStatus"), DedicatedBindingStatus);
	Result.TryGetStringField(TEXT("status"), DedicatedRoomStatus);
	Result.TryGetBoolField(TEXT("deviceOnline"), bDedicatedDeviceOnline);
	const bool bBound = DedicatedBindingStatus == TEXT("bound");
	if (bBound)
	{
		DedicatedPairingCode.Reset();
		DedicatedPairingId.Reset();
	}

	FString HostingMode;
	Result.TryGetStringField(TEXT("hostingMode"), HostingMode);
	const bool bRunning = HostingMode == TEXT("dedicated") &&
		(DedicatedRoomStatus == TEXT("online") || DedicatedRoomStatus == TEXT("starting"));
	const FString RoomStatus = DedicatedRoomStatus == TEXT("online") ? TEXT("在线")
		: DedicatedRoomStatus == TEXT("starting") ? TEXT("启动中")
		: DedicatedRoomStatus == TEXT("stopping") ? TEXT("关闭中") : TEXT("已停止");
	FString Status = FString::Printf(TEXT("设备%s · 房间%s"),
		bBound ? (bDedicatedDeviceOnline ? TEXT("已绑定，在线") : TEXT("已绑定，离线")) : TEXT("未绑定"), *RoomStatus);
	if (!DedicatedPairingCode.IsEmpty())
	{
		Status += TEXT("\n绑定码  ") + DedicatedPairingCode + TEXT("\n请在服务器设备上输入绑定码，再回来确认。");
	}
	DedicatedStatusLabel->SetText(FText::FromString(Status));
	DedicatedConfirmButton->SetIsEnabled(!DedicatedPairingId.IsEmpty());
	DedicatedPairButton->SetIsEnabled(!bBound);
	DedicatedSettingsButton->SetIsEnabled(!DedicatedRoomId.IsEmpty());
	DedicatedStopButton->SetIsEnabled(bBound && HostingMode == TEXT("dedicated"));
	DedicatedUnbindButton->SetIsEnabled(bBound);
	DedicatedEosButton->SetIsEnabled(!bDedicatedWaitingForRoom);
	DedicatedStartButton->SetIsEnabled(bBound && !bDedicatedWaitingForRoom);
	bDedicatedSettingsMapLocked = bRunning;
	if (bDedicatedChooseHosting && bRunning && !bDedicatedWaitingForRoom)
	{
		ShowDedicatedMessage(FText::FromString(TEXT("确认创建普通 EOS 房间后，当前自建房间将关闭。")));
	}

	if (bDedicatedChooseHosting && !bBound)
	{
		HandleDedicatedPanelClose();
		bConfirmEosOnCreate = false;
		OpenRoomInfoPanel(false);
	}
	else if (bDedicatedWaitingForRoom && HostingMode == TEXT("dedicated") && DedicatedRoomStatus == TEXT("online"))
	{
		if (auto* Rooms = GetRoomService()) { Rooms->FetchRoomDetails(DedicatedRoomId); }
	}
	else if (bDedicatedWaitingForRoom && (DedicatedRoomStatus == TEXT("failed") || !bDedicatedDeviceOnline))
	{
		StopDedicatedStatusPolling();
		ShowDedicatedMessage(FText::FromString(TEXT("设备离线或启动失败，请查看服务器日志")));
	}
}

void UMainSceneWidget::StartDedicatedStatusPolling()
{
	bDedicatedWaitingForRoom = true;
	DedicatedStartDeadline = FPlatformTime::Seconds() + 75.0;
	if (auto* Rooms = GetRoomService())
	{
		Rooms->OnRoomDetails.AddUniqueDynamic(this, &ThisClass::HandleDedicatedRoomDetails);
	}
	GetWorld()->GetTimerManager().SetTimer(DedicatedStatusTimer, this, &ThisClass::RefreshDedicatedPanel, 2.0f, true);
}

void UMainSceneWidget::StopDedicatedStatusPolling()
{
	bDedicatedWaitingForRoom = false;
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(DedicatedStatusTimer); }
}

void UMainSceneWidget::HandleDedicatedRoomDetails(const FMyBondageLifeServerRoom& Room)
{
	if (!bDedicatedWaitingForRoom || !Room.bDedicated || Room.RoomId != DedicatedRoomId) { return; }
	HandleDedicatedPanelClose();
	JoinOnlineRoom(Room);
}

void UMainSceneWidget::RunDedicatedAction(const FString& Path, const TSharedPtr<FJsonObject>& Body)
{
	auto* Rooms = GetRoomService();
	if (!Rooms || bDedicatedRequestPending) { return; }
	bDedicatedRequestPending = true;
	ShowDedicatedMessage(FText::FromString(TEXT("正在处理…")));
	Rooms->RequestDedicated(Path, TEXT("POST"), Body,
		[WeakThis = TWeakObjectPtr(this), Path](const FText& Error, const TSharedPtr<FJsonObject>& Result)
		{
			auto* Self = WeakThis.Get();
			if (!Self) { return; }
			Self->bDedicatedRequestPending = false;
			if (!Error.IsEmpty() || !Result)
			{
				Self->ShowDedicatedMessage(Error);
				Self->RefreshDedicatedPanel();
				return;
			}
			if (Path == TEXT("pairing"))
			{
				Result->TryGetStringField(TEXT("pairingRequestId"), Self->DedicatedPairingId);
				Result->TryGetStringField(TEXT("pairingCode"), Self->DedicatedPairingCode);
				Self->ShowDedicatedMessage(FText::FromString(TEXT("绑定码 10 分钟内有效")));
			}
			else if (Path == TEXT("start"))
			{
				if (Self->DedicatedPanel->IsVisible())
				{
					Self->ShowDedicatedMessage(FText::FromString(TEXT("等待服务器就绪…")));
					Self->StartDedicatedStatusPolling();
				}
			}
			else if (Path == TEXT("pairing/confirm"))
			{
				Self->DedicatedPairingCode.Reset();
				Self->DedicatedPairingId.Reset();
				Self->ShowDedicatedMessage(FText::FromString(TEXT("已确认，设备完成配对后可启动房间")));
			}
			else
			{
				Self->ShowDedicatedMessage(FText::FromString(Path == TEXT("stop") ? TEXT("已请求关闭房间") : TEXT("已解除绑定")));
			}
			if (Self->DedicatedPanel->IsVisible()) { Self->RefreshDedicatedPanel(); }
		});
}

void UMainSceneWidget::HandleDedicatedPair() { RunDedicatedAction(TEXT("pairing"), nullptr); }

void UMainSceneWidget::HandleDedicatedConfirm()
{
	if (DedicatedPairingId.IsEmpty()) { return; }
	auto Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("pairingRequestId"), DedicatedPairingId);
	RunDedicatedAction(TEXT("pairing/confirm"), Body);
}

void UMainSceneWidget::HandleDedicatedStop()
{
	StopDedicatedStatusPolling();
	RunDedicatedAction(TEXT("stop"), nullptr);
}

void UMainSceneWidget::HandleDedicatedUnbind()
{
	StopDedicatedStatusPolling();
	RunDedicatedAction(TEXT("unbind"), nullptr);
}

void UMainSceneWidget::HandleDedicatedDownload()
{
	FPlatformProcess::LaunchURL(DedicatedServerDownloadUrl, nullptr, nullptr);
}

void UMainSceneWidget::HandleDedicatedChecksumDownload()
{
	FPlatformProcess::LaunchURL(DedicatedServerChecksumUrl, nullptr, nullptr);
}

void UMainSceneWidget::HandleDedicatedInstallHelp()
{
	if (!RootCanvas) { return; }
	if (!DedicatedInstallHelpPanel)
	{
		DedicatedInstallHelpPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DedicatedInstallHelp"));
		DedicatedInstallHelpPanel->SetBrushColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.65f));
		DedicatedInstallHelpPanel->SetHorizontalAlignment(HAlign_Center);
		DedicatedInstallHelpPanel->SetVerticalAlignment(VAlign_Center);
		auto* OverlaySlot = RootCanvas->AddChildToCanvas(DedicatedInstallHelpPanel);
		OverlaySlot->SetAnchors(FAnchors(0, 0, 1, 1));
		OverlaySlot->SetOffsets(FMargin(0));
		OverlaySlot->SetZOrder(21);

		auto* Frame = WidgetTree->ConstructWidget<UBorder>();
		Frame->SetBrushColor(FLinearColor(0.018f, 0.025f, 0.036f, 1.0f));
		Frame->SetPadding(FMargin(26, 20));
		DedicatedInstallHelpPanel->SetContent(Frame);
		auto* Size = WidgetTree->ConstructWidget<USizeBox>();
		Size->SetWidthOverride(740);
		Frame->SetContent(Size);
		auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
		Size->SetContent(Column);

		auto* Title = WidgetTree->ConstructWidget<UTextBlock>();
		Title->SetText(FText::FromString(TEXT("自建服务器安装说明")));
		Title->SetFont(MyBondageLifeUI::Font(30));
		Title->SetJustification(ETextJustify::Center);
		Column->AddChildToVerticalBox(Title)->SetPadding(FMargin(0, 0, 0, 14));

		auto* ScrollSize = WidgetTree->ConstructWidget<USizeBox>();
		ScrollSize->SetMaxDesiredHeight(490);
		Column->AddChildToVerticalBox(ScrollSize)->SetPadding(FMargin(0, 0, 0, 14));
		auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
		ScrollSize->SetContent(Scroll);
		auto* Instructions = WidgetTree->ConstructWidget<UTextBlock>();
		Instructions->SetFont(MyBondageLifeUI::Font(20));
		Instructions->SetAutoWrapText(true);
		Instructions->SetWrapTextAt(705.0f);
		Instructions->SetText(FText::FromString(
			TEXT("首次安装\n")
			TEXT("1. 下载服务器 ZIP 和校验文件，核对 SHA256 后解压到 Windows 服务器。\n")
			TEXT("2. 安装 PowerShell 7.2 或更新版本，在防火墙放行入站 UDP 43771。通过路由器上网时，把 UDP 43771 转发到这台设备。\n")
			TEXT("3. 在游戏生成服务器绑定码，双击解压目录里的 StartServer.bat，按提示填公网 IPv4 和绑定码，再回游戏点「确认绑定」。\n")
			TEXT("4. 保持启动窗口运行。在主菜单点「创建房间」→「进入自建服务器房间」。\n\n")
			TEXT("更新服务器\n")
			TEXT("1. 在「我的服务器」点「关闭服务器房间」，再运行旧目录里的 StopServer.bat，保留设备绑定。\n")
			TEXT("2. 下载与玩家客户端同一发行版本的服务器 ZIP 和校验文件，核对 SHA256。\n")
			TEXT("3. 给旧解压目录改名留作备份，把新版完整解压到原路径的空目录。若改用其他路径，检查防火墙中的程序路径。\n")
			TEXT("4. 用原 Windows 用户运行新版 StartServer.bat。设备显示在线后重新开房，并实际进房确认。\n\n")
			TEXT("服务器配置参考（单房，最多 8 人）\n")
			TEXT("2–4 人可从 2 核（或 2 vCPU）、4 GB 内存、5 Mbps 上行起步。常开 8 人房建议 4 核（或 4 vCPU）、8 GB 内存、10 Mbps 上行。建议 SSD 至少留 10 GB。仅运行自建服无需独立显卡。以上为估算，满员表现以实际测试为准。校验命令和其他细节见包内《安装说明》。")));
		Scroll->AddChild(Instructions);

		CreateMenuButton(Column, TEXT("关闭"), 44, true)->OnClicked.AddUniqueDynamic(
			this, &ThisClass::HandleDedicatedInstallHelpClose);
	}
	DedicatedInstallHelpPanel->SetVisibility(ESlateVisibility::Visible);
	if (DedicatedPanel) { DedicatedPanel->SetIsEnabled(false); }
}

void UMainSceneWidget::HandleDedicatedInstallHelpClose()
{
	if (DedicatedInstallHelpPanel) { DedicatedInstallHelpPanel->SetVisibility(ESlateVisibility::Collapsed); }
	if (DedicatedPanel) { DedicatedPanel->SetIsEnabled(true); }
}

void UMainSceneWidget::HandleDedicatedSettings()
{
	if (DedicatedRoomId.IsEmpty() || bDedicatedRequestPending) { return; }
	HandleDedicatedPanelClose();
	OpenRoomInfoPanel(false, DedicatedRoomId);
	if (RoomInfoWidget)
	{
		if (UWidget* MapPanel = RoomInfoWidget->GetWidgetFromName(TEXT("W_Panel_Map")))
		{
			MapPanel->SetVisibility(bDedicatedSettingsMapLocked ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		}
		if (auto* Confirm = Cast<UTextBlock>(RoomInfoWidget->GetWidgetFromName(TEXT("W_Confirm_Label"))))
		{
			Confirm->SetText(FText::FromString(TEXT("保存房间设置")));
		}
	}
}

void UMainSceneWidget::HandleDedicatedStart()
{
	if (bDedicatedWaitingForRoom) { return; }
	auto Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("idempotencyKey"), FGuid::NewGuid().ToString(EGuidFormats::Digits));
	RunDedicatedAction(TEXT("start"), Body);
}

void UMainSceneWidget::HandleExplicitEos()
{
	if (bDedicatedRequestPending || bDedicatedWaitingForRoom) { return; }
	HandleDedicatedPanelClose();
	bConfirmEosOnCreate = true;
	OpenRoomInfoPanel(false);
}
