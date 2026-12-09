#include "SGeoLobbyWidget.h"

#include "Engine/World.h"
#include "GeoLobbyGameState.h"
#include "GeoLobbySnapshot.h"
#include "GeoPlaySettings.h"
#include "GeoPlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "GeoLobby"

namespace
{
	const FName RegularFont("Regular");
	const FName BoldFont("Bold");
	const FName FillBrush("WhiteBrush");

	FSlateFontInfo Font(int32 Size, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? BoldFont : RegularFont, Size);
	}

	const FGeoLobbyScreenStyle& ScreenStyle()
	{
		return UGeoPlaySettings::Get().LobbyScreen;
	}
}

void SGeoLobbyWidget::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	const FGeoLobbyScreenStyle& Style = ScreenStyle();

	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBox)
		.WidthOverride(Style.PanelWidth)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush(FillBrush))
			.BorderBackgroundColor(Style.PanelColor)
			.Padding(Style.PanelPadding)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(LOCTEXT("Title", "대기실")).Font(Font(Style.TitleFontSize, true))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(Style.HeaderPadding)
				[
					SNew(STextBlock).Text_Lambda([this] { return HeaderText; }).Font(Font(Style.TextFontSize)).ColorAndOpacity(Style.MuteColor)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox)
					.MaxDesiredHeight(Style.ListMaxHeight)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(Rows, SVerticalBox)
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(Style.HintPadding)
				[
					SNew(STextBlock).Text_Lambda([this] { return HintText; }).Font(Font(Style.TextFontSize)).AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton)
						.ContentPadding(Style.ButtonPadding)
						.IsEnabled_Lambda([this] { return !bStarting; })
						.ToolTipText(LOCTEXT("AreaEditorTip", "대기실을 나가 훈련지역 목록을 보고 새 훈련지역을 만듭니다. 돌아오면 대기실에 다시 접속합니다."))
						.OnClicked(this, &SGeoLobbyWidget::OnAreaEditorClicked)
						[
							SNew(STextBlock).Text(LOCTEXT("AreaEditor", "훈련지역 편집")).Font(Font(Style.NameFontSize, true))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNullWidget::NullWidget
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, Style.ButtonGap, 0.f)
					[
						SNew(SButton)
						.ContentPadding(Style.ButtonPadding)
						.IsEnabled_Lambda([this] { return !bStarting; })
						.OnClicked(this, &SGeoLobbyWidget::OnReadyClicked)
						[
							SNew(STextBlock).Text_Lambda([this] { return ReadyButtonText; }).Font(Font(Style.NameFontSize, true))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton)
						.ContentPadding(Style.StartButtonPadding)
						.Visibility_Lambda([this] { return bIsHost ? EVisibility::Visible : EVisibility::Collapsed; })
						.IsEnabled_Lambda([this] { return bIsHost && !bStarting; })
						.ToolTipText(LOCTEXT("StartTip", "대기 중인 모든 플레이어가 함께 필드로 이동합니다. (콘솔: GeoStart)"))
						.OnClicked(this, &SGeoLobbyWidget::OnStartClicked)
						[
							SNew(STextBlock).Text(LOCTEXT("Start", "시작")).Font(Font(Style.NameFontSize, true))
						]
					]
				]
			]
		]
	];

	HeaderText = LOCTEXT("Connecting", "서버 정보를 받는 중…");
	ReadyButtonText = LOCTEXT("Ready", "준비");
	RegisterActiveTimer(Style.RefreshSeconds, FWidgetActiveTimerDelegate::CreateSP(this, &SGeoLobbyWidget::Refresh));
}

EActiveTimerReturnType SGeoLobbyWidget::Refresh(double InCurrentTime, float InDeltaTime)
{
	AGeoPlayerController* PC = Owner.Get();
	UWorld* World = PC ? PC->GetWorld() : nullptr;
	const AGeoLobbyGameState* LobbyState = World ? World->GetGameState<AGeoLobbyGameState>() : nullptr;
	if (!LobbyState)
	{
		return EActiveTimerReturnType::Continue;
	}
	const FGeoLobbySnapshot Lobby = FGeoLobbySnapshot::Read(*LobbyState, PC->PlayerState);
	ListedCount = Lobby.Rows.Num();
	bStarting = Lobby.bStarting;
	if (Lobby.bFoundMe)
	{
		bIsHost = Lobby.bMeHost;
	}
	ShowTexts(Lobby, PC->GetLobbyMessage());

	const FString Signature = Lobby.RowsSignature();
	if (Signature != LastSignature)
	{
		LastSignature = Signature;
		RebuildRows(Lobby);
	}
	return EActiveTimerReturnType::Continue;
}

void SGeoLobbyWidget::ShowTexts(const FGeoLobbySnapshot& Lobby, const FText& ServerMessage)
{
	HeaderText = FText::Format(LOCTEXT("Header", "접속 {0} / {1}명 · 준비 {2}명 · {3}명이 모두 준비하면 자동으로 시작"),
		Lobby.Rows.Num(), Lobby.MaxPlayers, Lobby.ReadyCount, Lobby.PlayersToStart);
	ReadyButtonText = Lobby.bMeReady ? LOCTEXT("Unready", "준비 취소") : LOCTEXT("Ready", "준비");
	if (bStarting)
	{
		HintText = LOCTEXT("Starting", "필드로 이동하는 중…");
	}
	else if (!ServerMessage.IsEmpty())
	{
		HintText = ServerMessage;
	}
	else if (bIsHost)
	{
		HintText = LOCTEXT("HostHint", "방장입니다. 시작을 누르면 지금 대기 중인 모든 플레이어가 함께 필드로 이동합니다.");
	}
	else
	{
		HintText = Lobby.HostName.IsEmpty()
			? LOCTEXT("NoHost", "방장을 정하는 중…")
			: FText::Format(LOCTEXT("GuestHint", "방장({0})이 시작하면 필드로 이동합니다."), FText::FromString(Lobby.HostName));
	}
}

void SGeoLobbyWidget::RebuildRows(const FGeoLobbySnapshot& Lobby)
{
	const FGeoLobbyScreenStyle& Style = ScreenStyle();
	Rows->ClearChildren();
	for (int32 Index = 0; Index < Lobby.Rows.Num(); ++Index)
	{
		Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Style.RowGap)
		[
			MakeRow(Lobby.Rows[Index], Index + 1, Style)
		];
	}
}

TSharedRef<SWidget> SGeoLobbyWidget::MakeRow(const FGeoLobbyRow& Row, int32 Number, const FGeoLobbyScreenStyle& Style) const
{
	const FText Name = Row.bMe ? FText::Format(LOCTEXT("Me", "{0} (나)"), FText::FromString(Row.Name)) : FText::FromString(Row.Name);
	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush(FillBrush))
		.BorderBackgroundColor(Style.RowColor)
		.Padding(Style.RowPadding)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(Style.OrderColumnWidth)
				[
					SNew(STextBlock).Text(FText::AsNumber(Number)).Font(Font(Style.TextFontSize)).ColorAndOpacity(Style.MuteColor)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(Name).Font(Font(Style.NameFontSize, Row.bMe))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.ButtonGap, 0.f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("Host", "방장"))
				.Font(Font(Style.TextFontSize, true))
				.ColorAndOpacity(Style.HostColor)
				.Visibility(Row.bHost ? EVisibility::Visible : EVisibility::Hidden)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(Style.StateColumnWidth).HAlign(HAlign_Right)
				[
					SNew(STextBlock)
					.Text(Row.bReady ? LOCTEXT("RowReady", "준비") : LOCTEXT("RowWaiting", "대기"))
					.Font(Font(Style.TextFontSize, Row.bReady))
					.ColorAndOpacity(Row.bReady ? Style.ReadyColor : Style.MuteColor)
				]
			]
		];
}

FReply SGeoLobbyWidget::OnReadyClicked()
{
	if (AGeoPlayerController* PC = Owner.Get())
	{
		PC->ToggleReady();
	}
	return FReply::Handled();
}

FReply SGeoLobbyWidget::OnStartClicked()
{
	if (AGeoPlayerController* PC = Owner.Get())
	{
		PC->RequestStart();
	}
	return FReply::Handled();
}

FReply SGeoLobbyWidget::OnAreaEditorClicked()
{
	if (AGeoPlayerController* PC = Owner.Get())
	{
		PC->OpenAreaEditor();
	}
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
