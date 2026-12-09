#include "SGeoLobbyWidget.h"

#include "Engine/World.h"
#include "GeoLobbyGameState.h"
#include "GeoPlayerController.h"
#include "GeoPlayerState.h"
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
	const FLinearColor PanelColor(0.015f, 0.02f, 0.03f, 0.9f);
	const FLinearColor RowColor(1.f, 1.f, 1.f, 0.04f);
	const FLinearColor MuteColor(0.6f, 0.64f, 0.7f);
	const FLinearColor ReadyColor(0.35f, 0.85f, 0.45f);
	const FLinearColor HostColor(1.f, 0.78f, 0.3f);

	FSlateFontInfo Font(int32 Size, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	}

	struct FRow
	{
		int32 Order = 0;
		FString Name;
		bool bHost = false;
		bool bReady = false;
		bool bMe = false;
	};
}

void SGeoLobbyWidget::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;

	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBox)
		.WidthOverride(560.f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(PanelColor)
			.Padding(FMargin(24.f, 20.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(LOCTEXT("Title", "대기실")).Font(Font(24, true))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 12.f)
				[
					SNew(STextBlock).Text_Lambda([this] { return HeaderText; }).Font(Font(13)).ColorAndOpacity(MuteColor)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox)
					.MaxDesiredHeight(440.f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(Rows, SVerticalBox)
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 10.f)
				[
					SNew(STextBlock).Text_Lambda([this] { return HintText; }).Font(Font(13)).AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton)
						.ContentPadding(FMargin(18.f, 8.f))
						.IsEnabled_Lambda([this] { return !bStarting; })
						.ToolTipText(LOCTEXT("AreaEditorTip", "대기실을 나가 훈련지역 목록을 보고 새 훈련지역을 만듭니다. 돌아오면 대기실에 다시 접속합니다."))
						.OnClicked(this, &SGeoLobbyWidget::OnAreaEditorClicked)
						[
							SNew(STextBlock).Text(LOCTEXT("AreaEditor", "훈련지역 편집")).Font(Font(14, true))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNullWidget::NullWidget
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
					[
						SNew(SButton)
						.ContentPadding(FMargin(18.f, 8.f))
						.IsEnabled_Lambda([this] { return !bStarting; })
						.OnClicked(this, &SGeoLobbyWidget::OnReadyClicked)
						[
							SNew(STextBlock).Text_Lambda([this] { return ReadyButtonText; }).Font(Font(14, true))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton)
						.ContentPadding(FMargin(22.f, 8.f))
						.Visibility_Lambda([this] { return bIsHost ? EVisibility::Visible : EVisibility::Collapsed; })
						.IsEnabled_Lambda([this] { return bIsHost && !bStarting; })
						.ToolTipText(LOCTEXT("StartTip", "대기 중인 모든 플레이어가 함께 필드로 이동합니다. (콘솔: GeoStart)"))
						.OnClicked(this, &SGeoLobbyWidget::OnStartClicked)
						[
							SNew(STextBlock).Text(LOCTEXT("Start", "시작")).Font(Font(14, true))
						]
					]
				]
			]
		]
	];

	HeaderText = LOCTEXT("Connecting", "서버 정보를 받는 중…");
	ReadyButtonText = LOCTEXT("Ready", "준비");
	RegisterActiveTimer(0.25f, FWidgetActiveTimerDelegate::CreateSP(this, &SGeoLobbyWidget::Refresh));
}

EActiveTimerReturnType SGeoLobbyWidget::Refresh(double InCurrentTime, float InDeltaTime)
{
	AGeoPlayerController* PC = Owner.Get();
	UWorld* World = PC ? PC->GetWorld() : nullptr;
	const AGeoLobbyGameState* Lobby = World ? World->GetGameState<AGeoLobbyGameState>() : nullptr;
	if (!Lobby)
	{
		return EActiveTimerReturnType::Continue;
	}
	const APlayerState* MyState = PC->PlayerState;

	TArray<FRow> List;
	FString HostName;
	int32 ReadyCount = 0;
	bool bMeReady = false;
	for (APlayerState* PS : Lobby->PlayerArray)
	{
		const AGeoPlayerState* GPS = Cast<AGeoPlayerState>(PS);
		if (!GPS)
		{
			continue;
		}
		FRow& Row = List.AddDefaulted_GetRef();
		Row.Order = GPS->GetJoinOrder();
		Row.Name = GPS->GetPlayerName();
		Row.bHost = GPS->IsHost();
		Row.bReady = GPS->IsReady();
		Row.bMe = GPS == MyState;
		ReadyCount += Row.bReady ? 1 : 0;
		if (Row.bHost)
		{
			HostName = Row.Name;
		}
		if (Row.bMe)
		{
			bIsHost = Row.bHost;
			bMeReady = Row.bReady;
		}
	}
	// Join order is the same on every client (PlayerArray order is not); not-yet-numbered players go last.
	List.Sort([](const FRow& A, const FRow& B)
	{
		const int32 OA = A.Order > 0 ? A.Order : MAX_int32;
		const int32 OB = B.Order > 0 ? B.Order : MAX_int32;
		return OA != OB ? OA < OB : A.Name < B.Name;
	});
	ListedCount = List.Num();
	bStarting = Lobby->IsStarting();

	HeaderText = FText::Format(LOCTEXT("Header", "접속 {0} / {1}명 · 준비 {2}명 · {3}명이 모두 준비하면 자동으로 시작"),
		List.Num(), Lobby->GetMaxPlayers(), ReadyCount, Lobby->GetPlayersToStart());
	ReadyButtonText = bMeReady ? LOCTEXT("Unready", "준비 취소") : LOCTEXT("Ready", "준비");
	const FString& Message = PC->GetLobbyMessage();
	if (bStarting)
	{
		HintText = LOCTEXT("Starting", "필드로 이동하는 중…");
	}
	else if (!Message.IsEmpty())
	{
		HintText = FText::FromString(Message);
	}
	else if (bIsHost)
	{
		HintText = LOCTEXT("HostHint", "방장입니다. 시작을 누르면 지금 대기 중인 모든 플레이어가 함께 필드로 이동합니다.");
	}
	else
	{
		HintText = HostName.IsEmpty()
			? LOCTEXT("NoHost", "방장을 정하는 중…")
			: FText::Format(LOCTEXT("GuestHint", "방장({0})이 시작하면 필드로 이동합니다."), FText::FromString(HostName));
	}

	FString Signature;
	for (const FRow& Row : List)
	{
		Signature += FString::Printf(TEXT("%d|%s|%d|%d|%d;"), Row.Order, *Row.Name, Row.bHost, Row.bReady, Row.bMe);
	}
	if (Signature == LastSignature)
	{
		return EActiveTimerReturnType::Continue;
	}
	LastSignature = Signature;

	Rows->ClearChildren();
	for (int32 i = 0; i < List.Num(); ++i)
	{
		const FRow& Row = List[i];
		const FText Name = Row.bMe ? FText::Format(LOCTEXT("Me", "{0} (나)"), FText::FromString(Row.Name)) : FText::FromString(Row.Name);
		Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(RowColor)
			.Padding(FMargin(10.f, 6.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(36.f)
					[
						SNew(STextBlock).Text(FText::AsNumber(i + 1)).Font(Font(13)).ColorAndOpacity(MuteColor)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(Name).Font(Font(14, Row.bMe))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("Host", "방장"))
					.Font(Font(13, true))
					.ColorAndOpacity(HostColor)
					.Visibility(Row.bHost ? EVisibility::Visible : EVisibility::Hidden)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(48.f).HAlign(HAlign_Right)
					[
						SNew(STextBlock)
						.Text(Row.bReady ? LOCTEXT("RowReady", "준비") : LOCTEXT("RowWaiting", "대기"))
						.Font(Font(13, Row.bReady))
						.ColorAndOpacity(Row.bReady ? ReadyColor : MuteColor)
					]
				]
			]
		];
	}
	return EActiveTimerReturnType::Continue;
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
