#include "KMMainMenuWidget.h"
#include "KMStorySettings.h"
#include "KMStoryUIStyle.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "Misc/FileHelper.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
const FLinearColor Ink=FColor(240,231,236);
const FLinearColor Secondary=FColor(186,168,185);
const FLinearColor Panel=FColor(30,25,34);
const FLinearColor Edge=FColor(85,67,87);
const FLinearColor Accent=FColor(167,128,155);
const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }

const FButtonStyle& ButtonStyle()
{
    static const FButtonStyle Style=FButtonStyle(FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button"))
        .SetNormal(FSlateColorBrush(FLinearColor(FColor(52,42,57))))
        .SetHovered(FSlateColorBrush(FLinearColor(FColor(78,60,81))))
        .SetPressed(FSlateColorBrush(FLinearColor(FColor(99,71,100))));
    return Style;
}

const FSliderStyle& SliderStyle()
{
    static const FSliderStyle Style=FSliderStyle(FCoreStyle::Get().GetWidgetStyle<FSliderStyle>("Slider"))
        .SetNormalBarImage(FSlateColorBrush(Edge)).SetHoveredBarImage(FSlateColorBrush(Accent))
        .SetNormalThumbImage(FSlateRoundedBoxBrush(Accent,2.f,FVector2D(9,14)))
        .SetHoveredThumbImage(FSlateRoundedBoxBrush(Ink,2.f,FVector2D(9,14)));
    return Style;
}

TSharedRef<STextBlock> Label(const FText& Text,int32 Size=18,bool bTitle=false)
{
    return SNew(STextBlock).Text(Text).Font(KMStoryUI::Font(Size,bTitle)).ColorAndOpacity(Ink);
}

TSharedRef<SButton> Button(const TCHAR* Text, FOnClicked OnClick,bool bPrimary=false)
{
    return SNew(SButton).ButtonStyle(&ButtonStyle()).ButtonColorAndOpacity(bPrimary ? FLinearColor(1.48f,1.38f,1.47f):FLinearColor::White)
        .ContentPadding(FMargin(16,9)).HAlign(HAlign_Left).OnClicked(MoveTemp(OnClick))
        [Label(FText::FromString(Text))];
}

FText ResolutionText(FIntPoint Resolution)
{
    return FText::FromString(FString::Printf(TEXT("%d × %d"),Resolution.X,Resolution.Y));
}

class SKMMenuShade final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SKMMenuShade) {} SLATE_END_ARGS()
    void Construct(const FArguments&) {}
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle&,bool) const override
    {
        const FVector2D Size=Geometry.GetLocalSize();
        TArray<FSlateGradientStop> Stops;
        Stops.Emplace(FVector2D(0,0),FLinearColor(.012f,.008f,.015f,.96f));
        Stops.Emplace(FVector2D(Size.X*.35f,0),FLinearColor(.012f,.008f,.015f,.87f));
        Stops.Emplace(FVector2D(Size.X*.66f,0),FLinearColor(.012f,.008f,.015f,.02f));
        FSlateDrawElement::MakeGradient(Out,Layer,Geometry.ToPaintGeometry(),Stops,Orient_Vertical);
        return Layer;
    }
};

class SKMMainMenu final : public SCompoundWidget
{
    enum class EPage { Main, Settings, Credits };
    using FResolutionOption=TSharedPtr<FIntPoint>;

public:
    SLATE_BEGIN_ARGS(SKMMainMenu) {}
        SLATE_ARGUMENT(UKMStorySettingsSubsystem*,Settings)
        SLATE_EVENT(FSimpleDelegate,Start)
        SLATE_EVENT(FSimpleDelegate,Quit)
        SLATE_EVENT(FSimpleDelegate,BrightnessChanged)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Settings=Args._Settings;
        Start=Args._Start;
        Quit=Args._Quit;
        BrightnessChanged=Args._BrightnessChanged;
        ChildSlot
        [
            SNew(SOverlay)
            +SOverlay::Slot()[SNew(SKMMenuShade).Visibility(EVisibility::HitTestInvisible)]
            +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(FMargin(0,18))
            [
                SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
                [
                    SNew(SBox).Padding(FMargin(64,0,16,0))
                    .Visibility_Lambda([this] { return Page==EPage::Main ? EVisibility::Visible:EVisibility::HitTestInvisible; })
                    [
                        SNew(SVerticalBox)
                        +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,2)
                        [Label(INVTEXT("뉴-요크 빌라"),46,true)]
                        +SVerticalBox::Slot().AutoHeight()
                        [
                            SNew(SHorizontalBox)
                            +SHorizontalBox::Slot().AutoWidth()[Label(INVTEXT("관리인"),56,true)]
                            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(15,0,0,14)
                            [SNew(STextBlock).Text(INVTEXT("(Demo)")).Font(KMStoryUI::Font(15)).ColorAndOpacity(Secondary)]
                        ]
                        +SVerticalBox::Slot().AutoHeight().Padding(0,14,0,26)
                        [SNew(SBox).WidthOverride(278).HeightOverride(1).HAlign(HAlign_Fill)
                            [SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Accent).Padding(0)]]
                        +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
                        [
                            SNew(SBox).WidthOverride(278)
                            [
                                SNew(SVerticalBox)
                                +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,7)
                                [Button(TEXT("게임 시작"),FOnClicked::CreateSP(this,&SKMMainMenu::StartClicked),true)]
                                +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,7)
                                [Button(TEXT("설정"),FOnClicked::CreateSP(this,&SKMMainMenu::OpenPopup,EPage::Settings))]
                                +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,7)
                                [Button(TEXT("크레딧"),FOnClicked::CreateSP(this,&SKMMainMenu::OpenPopup,EPage::Credits))]
                                +SVerticalBox::Slot().AutoHeight()
                                [Button(TEXT("게임 종료"),FOnClicked::CreateSP(this,&SKMMainMenu::QuitClicked))]
                            ]
                        ]
                    ]
                ]
            ]
            +SOverlay::Slot()[SAssignNew(Modal,SBox).Visibility(EVisibility::Collapsed)]
        ];
    }

    virtual bool SupportsKeyboardFocus() const override { return true; }

    virtual FReply OnPreviewKeyDown(const FGeometry&,const FKeyEvent& Event) override
    {
        const FKey Key=Event.GetKey();
        if(PendingKey.IsSet())
        {
            if(Key==EKeys::Escape)
            {
                PendingKey.Reset();
                KeyStatus=FText::GetEmpty();
            }
            else if(Settings.IsValid() && Settings->SetControlKey(*PendingKey,Key))
            {
                PendingKey.Reset();
                KeyStatus=FText::GetEmpty();
            }
            else KeyStatus=INVTEXT("이미 쓰는 키이거나 지정할 수 없는 키입니다.");
            return FReply::Handled();
        }
        if(Key==EKeys::Escape && Page!=EPage::Main) return ClosePopup();
        return FReply::Unhandled();
    }

private:
    TWeakObjectPtr<UKMStorySettingsSubsystem> Settings;
    FSimpleDelegate Start, Quit, BrightnessChanged;
    TSharedPtr<SBox> Modal;
    EPage Page=EPage::Main;
    TOptional<EKMStoryControl> PendingKey;
    FText KeyStatus;
    TArray<FResolutionOption> Resolutions;

    FReply StartClicked()
    {
        SetEnabled(false);
        Start.ExecuteIfBound();
        return FReply::Handled();
    }

    FReply QuitClicked()
    {
        Quit.ExecuteIfBound();
        return FReply::Handled();
    }

    FReply OpenPopup(EPage NewPage)
    {
        Page=NewPage;
        KeyStatus=FText::GetEmpty();
        const bool bSettings=Page==EPage::Settings;
        const TSharedRef<SWidget> Body=bSettings ? SettingsBody():CreditsBody();
        Modal->SetContent(
            SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(.008f,.004f,.01f,.56f))
            .Padding(22).HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
                [
                    SNew(SBox).WidthOverride(bSettings ? 590.f:650.f)
                    [
                        SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Edge).Padding(1)
                        [
                            SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Panel).Padding(24)
                            [
                                SNew(SVerticalBox)
                                +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,16)
                                [
                                    SNew(SHorizontalBox)
                                    +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
                                    [Label(bSettings ? INVTEXT("설정"):INVTEXT("크레딧"),29,true)]
                                    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                                    [Button(TEXT("닫기"),FOnClicked::CreateSP(this,&SKMMainMenu::ClosePopup))]
                                ]
                                +SVerticalBox::Slot().AutoHeight()[Body]
                            ]
                        ]
                    ]
                ]
            ]);
        Modal->SetVisibility(EVisibility::Visible);
        return FReply::Handled().SetUserFocus(SharedThis(this));
    }

    FReply ClosePopup()
    {
        if(Settings.IsValid() && Settings->IsDirty() && !Settings->SavePreferences())
        {
            KeyStatus=INVTEXT("설정을 저장하지 못했습니다. 닫기를 눌러 다시 시도하세요.");
            return FReply::Handled();
        }
        PendingKey.Reset();
        Modal->SetVisibility(EVisibility::Collapsed);
        Modal->SetContent(SNullWidget::NullWidget);
        Page=EPage::Main;
        return FReply::Handled().SetUserFocus(SharedThis(this));
    }

    TSharedRef<SWidget> SettingsBody()
    {
        TSharedRef<SUniformGridPanel> Keys=SNew(SUniformGridPanel).SlotPadding(FMargin(0,3,8,3));
        const TCHAR* Names[]={TEXT("앞으로"),TEXT("뒤로"),TEXT("왼쪽"),TEXT("오른쪽"),TEXT("달리기"),TEXT("상호작용")};
        for(int32 I=0; I<UE_ARRAY_COUNT(Names); ++I)
        {
            const auto Control=static_cast<EKMStoryControl>(I);
            Keys->AddSlot(I%2,I/2)
            [
                SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0,0,5,0)
                [Label(FText::FromString(Names[I]),15)]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [
                    SNew(SBox).WidthOverride(110)
                    [
                        SNew(SButton).ButtonStyle(&ButtonStyle()).HAlign(HAlign_Center).ContentPadding(FMargin(4,6))
                        .OnClicked_Lambda([this,Control]
                        {
                            PendingKey=Control;
                            KeyStatus=INVTEXT("새 키를 누르세요.  Esc 취소");
                            return FReply::Handled().SetUserFocus(SharedThis(this));
                        })
                        [
                            SNew(STextBlock).Font(KMStoryUI::Font(14)).ColorAndOpacity(Ink).Text_Lambda([this,Control]
                            {
                                if(PendingKey.IsSet() && *PendingKey==Control) return INVTEXT("키 입력");
                                return (Settings.IsValid() ? Settings->GetControlKey(Control):UKMStorySettingsSubsystem::DefaultControlKey(Control)).GetDisplayName();
                            })
                        ]
                    ]
                ]
            ];
        }
        return SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,12)[ResolutionRow()]
            +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)[SliderRow(INVTEXT("전체 음량"),0,0.f,1.f)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,17)[SliderRow(INVTEXT("화면 밝기"),5,.65f,1.45f)]
            +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,7)
            [
                SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Label(INVTEXT("키 설정"),20,true)]
                +SHorizontalBox::Slot().AutoWidth()
                [Button(TEXT("키 기본값"),FOnClicked::CreateLambda([this]
                    { if(Settings.IsValid()) Settings->ResetControlKeys(); return FReply::Handled(); }))]
            ]
            +SVerticalBox::Slot().AutoHeight()[Keys]
            +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)
            [
                SNew(SBox).HeightOverride(22)
                [SNew(STextBlock).Font(KMStoryUI::Font(14)).ColorAndOpacity(Secondary).Text_Lambda([this] { return KeyStatus; })]
            ];
    }

    TSharedRef<SWidget> ResolutionRow()
    {
        const UGameUserSettings* Video=GEngine->GetGameUserSettings();
        const FIntPoint Current=Video->GetScreenResolution();
        const FIntPoint Desktop=Video->GetDesktopResolution();
        const bool bKnownDesktop=Desktop.X>0 && Desktop.Y>0;
        Resolutions.Reset();
        FResolutionOption Selection;
        const FIntPoint Common[]={{800,450},{1024,576},{1280,720},{1366,768},{1600,900},{1920,1080},{2560,1440},{3840,2160}};
        for(FIntPoint Size:Common)
        {
            if(bKnownDesktop && (Size.X>Desktop.X || Size.Y>Desktop.Y)) continue;
            Resolutions.Add(MakeShared<FIntPoint>(Size));
            if(Size==Current) Selection=Resolutions.Last();
        }
        if(!Selection)
        {
            Selection=MakeShared<FIntPoint>(Current);
            Resolutions.Add(Selection);
        }
        return SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Label(INVTEXT("해상도"),17)]
            +SHorizontalBox::Slot().AutoWidth()
            [
                SNew(SBox).WidthOverride(176)
                [
                    SNew(SComboBox<FResolutionOption>).OptionsSource(&Resolutions).InitiallySelectedItem(Selection)
                    .ButtonStyle(&ButtonStyle()).ForegroundColor(Ink).ContentPadding(FMargin(12,7))
                    .OnGenerateWidget_Lambda([](FResolutionOption Option) -> TSharedRef<SWidget> { return Label(ResolutionText(*Option),15); })
                    .OnSelectionChanged_Lambda([](FResolutionOption Option,ESelectInfo::Type)
                    {
                        auto* VideoSettings=GEngine->GetGameUserSettings();
                        if(!Option || VideoSettings->GetScreenResolution()==*Option) return;
                        VideoSettings->SetScreenResolution(*Option);
                        VideoSettings->ApplyResolutionSettings(false);
                        VideoSettings->ConfirmVideoMode();
                        VideoSettings->SaveSettings();
                    })
                    [
                        SNew(STextBlock).Font(KMStoryUI::Font(15)).ColorAndOpacity(Ink)
                        .Text_Lambda([] { return ResolutionText(GEngine->GetGameUserSettings()->GetScreenResolution()); })
                    ]
                ]
            ];
    }

    TSharedRef<SWidget> SliderRow(const FText& Title,int32 Index,float Minimum,float Maximum)
    {
        return SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()
            [
                SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1)[Label(Title,17)]
                +SHorizontalBox::Slot().AutoWidth()
                [
                    SNew(STextBlock).Font(KMStoryUI::Font(15)).ColorAndOpacity(Secondary).Text_Lambda([this,Index]
                    { return FText::FromString(FString::Printf(TEXT("%.0f%%"),100.f*Value(Index))); })
                ]
            ]
            +SVerticalBox::Slot().AutoHeight().Padding(0,3,0,0)
            [
                SNew(SSlider).Style(&SliderStyle()).MinValue(Minimum).MaxValue(Maximum).StepSize(.05f).RequiresControllerLock(false)
                .Value_Lambda([this,Index] { return Value(Index); })
                .OnValueChanged_Lambda([this,Index](float NewValue)
                {
                    if(Settings.IsValid()) Settings->SetValue(Index,NewValue);
                    if(Index==5) BrightnessChanged.ExecuteIfBound();
                })
            ];
    }

    float Value(int32 Index) const { return Settings.IsValid() ? Settings->GetValue(Index):1.f; }

    TSharedRef<SWidget> CreditsBody()
    {
        FString Credits;
        if(!FFileHelper::LoadFileToString(Credits,*(FPaths::ProjectContentDir()/TEXT("ThirdPartyNotices/MainMenuCredits.txt"))))
            Credits=TEXT("사용 에셋 고지를 불러오지 못했습니다.");
        return SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,4)[Label(INVTEXT("제작자   김"))]
            +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,18)[Label(INVTEXT("도우미   놩(Codex)"))]
            +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,8)[Label(INVTEXT("사용 에셋 및 라이선스"),21,true)]
            +SVerticalBox::Slot().AutoHeight()
            [
                SNew(SBox).HeightOverride(290)
                [
                    SNew(SScrollBox)
                    +SScrollBox::Slot().Padding(0,0,12,0)
                    [SNew(STextBlock).Font(KMStoryUI::Font(14)).ColorAndOpacity(Secondary)
                        .AutoWrapText(true).LineHeightPercentage(1.35f).Text(FText::FromString(Credits))]
                ]
            ];
    }
};
}

TSharedRef<SWidget> MakeKMMainMenu(
    UKMStorySettingsSubsystem* Settings,FSimpleDelegate Start,FSimpleDelegate Quit,FSimpleDelegate BrightnessChanged)
{
    return SNew(SKMMainMenu).Settings(Settings).Start(MoveTemp(Start)).Quit(MoveTemp(Quit)).BrightnessChanged(MoveTemp(BrightnessChanged));
}
