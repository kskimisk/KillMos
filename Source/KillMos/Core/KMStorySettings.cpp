#include "KMStorySettings.h"
#include "KMPhoneStyle.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameInstance.h"
#include "Components/AudioComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerInput.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SButton.h"
#include "Styling/CoreStyle.h"

namespace
{
const FName ControlNames[]={TEXT("Forward"), TEXT("Backward"), TEXT("Left"), TEXT("Right"), TEXT("Sprint"), TEXT("Interact")};
const FKey DefaultKeys[]={EKeys::W, EKeys::S, EKeys::A, EKeys::D, EKeys::LeftShift, EKeys::F};

bool IsAvailableControlKey(const FKey& Key)
{
    if(Key==EKeys::Up || Key==EKeys::Down || Key==EKeys::Left || Key==EKeys::Right ||
       Key==EKeys::LeftShift || Key==EKeys::RightShift || Key==EKeys::SpaceBar) return true;
    const FString Name=Key.GetFName().ToString();
    return Name.Len()==1 && Name[0]>=TEXT('A') && Name[0]<=TEXT('Z') && !FString(TEXT("EGHMPQR")).Contains(Name);
}
}

void UKMStoryPreferences::Sanitize()
{
    auto Safe=[](float Value,float Min,float Max) { return FMath::IsFinite(Value) ? FMath::Clamp(Value,Min,Max):1.f; };
    Master=Safe(Master,0,1); Effects=Safe(Effects,0,1); Ambience=Safe(Ambience,0,1);
    Sensitivity=Safe(Sensitivity,.25f,3.f);
    FieldOfView=FMath::IsFinite(FieldOfView) ? FMath::Clamp(FieldOfView,70.f,110.f):90.f;
    Brightness=Safe(Brightness,.65f,1.45f);
}
UKMStorySettingsSubsystem* UKMStorySettingsSubsystem::Get(const UObject* Context)
{
    auto* GI=Context ? UGameplayStatics::GetGameInstance(Context):nullptr;
    return GI ? GI->GetSubsystem<UKMStorySettingsSubsystem>():nullptr;
}
void UKMStorySettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    FString Slot=SaveSlot;
#if !UE_BUILD_SHIPPING
    FParse::Value(FCommandLine::Get(),TEXT("KMSettingsSlot="),Slot);
#endif
    LoadPreferences(Slot);
}
void UKMStorySettingsSubsystem::Deinitialize()
{
    if(bDirty) SavePreferences();
    if(bMixPushed && GetWorld()) UGameplayStatics::PopSoundMixModifier(this,Mix);
    Super::Deinitialize();
}
void UKMStorySettingsSubsystem::LoadPreferences(const FString& Slot)
{
    SaveSlot=Slot;
    Preferences=nullptr;
    if(UGameplayStatics::DoesSaveGameExist(SaveSlot,0))
        if(auto* Saved=Cast<UKMStoryPreferences>(UGameplayStatics::LoadGameFromSlot(SaveSlot,0)); Saved && Saved->Version==1) Preferences=Saved;
    if(!Preferences) Preferences=NewObject<UKMStoryPreferences>(this);
    Preferences->Sanitize(); bDirty=false; bSaveError=false;
    ApplyAudio();
}
bool UKMStorySettingsSubsystem::SavePreferences()
{
    if(!Preferences) return false;
    Preferences->Sanitize();
    bSaveError=!UGameplayStatics::SaveGameToSlot(Preferences,SaveSlot,0);
    if(!bSaveError) bDirty=false;
    return !bSaveError;
}
float UKMStorySettingsSubsystem::GetValue(int Index) const
{
    if(!Preferences) return Index==4 ? 90.f:1.f;
    if(Index==5) return Preferences->Brightness;
    if(Index==4) return Preferences->FieldOfView;
    return Index==0 ? Preferences->Master:Index==1 ? Preferences->Effects:Index==2 ? Preferences->Ambience:Preferences->Sensitivity;
}
void UKMStorySettingsSubsystem::SetValue(int Index,float Value)
{
    if(!Preferences) Preferences=NewObject<UKMStoryPreferences>(this);
    if(Index==0) Preferences->Master=Value;
    else if(Index==1) Preferences->Effects=Value;
    else if(Index==2) Preferences->Ambience=Value;
    else if(Index==3) Preferences->Sensitivity=Value;
    else if(Index==4) Preferences->FieldOfView=Value;
    else if(Index==5) Preferences->Brightness=Value;
    else return;
    Preferences->Sanitize(); bDirty=true;
    if(Index>=0 && Index<=2) ApplyAudio();
}

FKey UKMStorySettingsSubsystem::DefaultControlKey(EKMStoryControl Control)
{
    return DefaultKeys[static_cast<uint8>(Control)];
}

FKey UKMStorySettingsSubsystem::GetControlKey(EKMStoryControl Control) const
{
    const FKey* Key=Preferences ? Preferences->KeyOverrides.Find(ControlNames[static_cast<uint8>(Control)]) : nullptr;
    return Key && IsAvailableControlKey(*Key) ? *Key : DefaultControlKey(Control);
}

bool UKMStorySettingsSubsystem::SetControlKey(EKMStoryControl Control, const FKey& Key)
{
    if(!Preferences || !IsAvailableControlKey(Key)) return false;
    const int32 Index=static_cast<uint8>(Control);
    for(int32 Other=0; Other<UE_ARRAY_COUNT(ControlNames); ++Other)
    {
        if(Other!=Index && GetControlKey(static_cast<EKMStoryControl>(Other))==Key) return false;
    }
    if(Control!=EKMStoryControl::Sprint && Key==EKeys::RightShift &&
       GetControlKey(EKMStoryControl::Sprint)==EKeys::LeftShift) return false;
    if(Control==EKMStoryControl::Sprint && Key==EKeys::LeftShift)
    {
        for(int32 Other=0; Other<UE_ARRAY_COUNT(ControlNames); ++Other)
            if(Other!=Index && GetControlKey(static_cast<EKMStoryControl>(Other))==EKeys::RightShift) return false;
    }
    if(Key==DefaultControlKey(Control)) Preferences->KeyOverrides.Remove(ControlNames[Index]);
    else Preferences->KeyOverrides.Add(ControlNames[Index],Key);
    bDirty=true;
    return true;
}

void UKMStorySettingsSubsystem::ResetControlKeys()
{
    if(Preferences && !Preferences->KeyOverrides.IsEmpty())
    {
        Preferences->KeyOverrides.Reset();
        bDirty=true;
    }
}

void UKMStorySettingsSubsystem::ApplyControlKeys(UPlayerInput& Input) const
{
    const FName Axes[]={TEXT("MoveForward"), TEXT("MoveForward"), TEXT("MoveRight"), TEXT("MoveRight")};
    const float Scales[]={1.f,-1.f,-1.f,1.f};
    for(int32 I=0; I<UE_ARRAY_COUNT(Axes); ++I)
    {
        const FKey Key=GetControlKey(static_cast<EKMStoryControl>(I));
        if(Key==DefaultKeys[I]) continue;
        Input.RemoveAxisMapping({Axes[I],DefaultKeys[I],Scales[I]});
        Input.AddAxisMapping({Axes[I],Key,Scales[I]});
    }
    const FKey Interaction=GetControlKey(EKMStoryControl::Interact);
    if(Interaction!=EKeys::F)
    {
        Input.RemoveActionMapping({TEXT("Interact"),EKeys::F});
        Input.AddActionMapping({TEXT("Interact"),Interaction});
    }
}

FString UKMStorySettingsSubsystem::DescribeControls(FString Hint) const
{
    const FKey Sprint=GetControlKey(EKMStoryControl::Sprint);
    if(Sprint!=EKeys::LeftShift)
        Hint.ReplaceInline(TEXT("Shift"),*Sprint.GetDisplayName().ToString());
    if(Hint.Contains(TEXT("WASD")))
    {
        const EKMStoryControl Movement[]={EKMStoryControl::Forward,EKMStoryControl::Left,EKMStoryControl::Backward,EKMStoryControl::Right};
        const FString Directions=FString::JoinBy(Movement,TEXT("/"),
            [this](EKMStoryControl Control) { return GetControlKey(Control).GetDisplayName().ToString(); });
        if(Directions!=TEXT("W/A/S/D")) Hint.ReplaceInline(TEXT("WASD"),*Directions);
    }
    const FKey Interact=GetControlKey(EKMStoryControl::Interact);
    if(Interact!=EKeys::F)
        Hint.ReplaceInline(TEXT("F "),*(Interact.GetDisplayName().ToString()+TEXT(" ")));
    return Hint;
}

void UKMStorySettingsSubsystem::ApplyBrightness(UCameraComponent& Camera) const
{
    const float Gain=GetValue(5);
    Camera.PostProcessSettings.bOverride_ColorGain=!FMath::IsNearlyEqual(Gain,1.f);
    Camera.PostProcessSettings.ColorGain=FVector4(Gain,Gain,Gain,1.f);
}
void UKMStorySettingsSubsystem::ResetPreferences()
{
    auto* Defaults=NewObject<UKMStoryPreferences>(this);
    if(Preferences)
    {
        // The in-game settings reset only the values shown in its own panel.
        Defaults->Brightness=Preferences->Brightness;
        Defaults->KeyOverrides=Preferences->KeyOverrides;
    }
    Preferences=Defaults;
    bDirty=true;
    ApplyAudio();
    SavePreferences();
}
void UKMStorySettingsSubsystem::AttachAudio(UAudioComponent* Audio,bool Ambience)
{
    if(!Audio) return;
    if(!EffectsClass) EffectsClass=LoadObject<USoundClass>(nullptr,TEXT("/Game/Story/SC_StoryEffects.SC_StoryEffects"));
    if(!AmbienceClass) AmbienceClass=LoadObject<USoundClass>(nullptr,TEXT("/Game/Story/SC_StoryAmbience.SC_StoryAmbience"));
    Audio->SoundClassOverride=Ambience ? AmbienceClass:EffectsClass;
    ApplyAudio();
}
void UKMStorySettingsSubsystem::ApplyAudio()
{
    if(!GetWorld() || !EffectsClass || !AmbienceClass) return;
    if(!Mix)
    {
        Mix=NewObject<USoundMix>(this); Mix->Duration=-1; Mix->FadeInTime=0; Mix->FadeOutTime=0;
    }
    UGameplayStatics::SetSoundMixClassOverride(this,Mix,EffectsClass,GetValue(0)*GetValue(1),1,.05f,false);
    UGameplayStatics::SetSoundMixClassOverride(this,Mix,AmbienceClass,GetValue(0)*GetValue(2),1,.05f,false);
    if(!bMixPushed) { UGameplayStatics::PushSoundMixModifier(this,Mix); bMixPushed=true; }
}

namespace
{
class SKMStorySettingsMenu : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SKMStorySettingsMenu) {}
        SLATE_ARGUMENT(UKMStorySettingsSubsystem*,Settings)
        SLATE_EVENT(FSimpleDelegate,Resume)
        SLATE_EVENT(FSimpleDelegate,Restore)
        SLATE_EVENT(FSimpleDelegate,Quit)
        SLATE_ARGUMENT(bool,CanRestore)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Settings=Args._Settings; Resume=Args._Resume; Restore=Args._Restore; Quit=Args._Quit; bCanRestore=Args._CanRestore;
        Font=KMStoryUI::Font(17); TitleFont=KMStoryUI::Font(27,true);
        TSharedPtr<SVerticalBox> Rows;
        ChildSlot
        [ SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0,0,0,.76f))
          .HAlign(HAlign_Center).VAlign(VAlign_Center)
          [ SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            [ SNew(SBox).WidthOverride(600)
            [ SNew(SBorder).BorderImage(KMPhoneStyle::Card()).BorderBackgroundColor(KMStoryUI::Surface).Padding(28)
              [ SAssignNew(Rows,SVerticalBox) ] ] ] ] ];
        Rows->AddSlot().AutoHeight().Padding(0,0,0,20)[SNew(STextBlock).Text(FText::FromString(TEXT("일시정지 · 설정"))).Font(TitleFont).ColorAndOpacity(KMStoryUI::Ink)];
        const TCHAR* Labels[]={TEXT("전체 음량"),TEXT("효과음"),TEXT("환경음"),TEXT("마우스 감도"),TEXT("시야각 · 어지러우면 넓게")};
        for(int I=0; I<5; ++I)
        {
            Rows->AddSlot().AutoHeight().Padding(0,5)
            [ SNew(SHorizontalBox)
              +SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Text(FText::FromString(Labels[I])).Font(Font).ColorAndOpacity(KMStoryUI::Ink)]
              +SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Font(Font).ColorAndOpacity(KMStoryUI::Muted).Text_Lambda([this,I]()
                { const float V=Value(I); return FText::FromString(I==4 ? FString::Printf(TEXT("%.0f°"),V):I==3 ? FString::Printf(TEXT("%.2f배"),V):FString::Printf(TEXT("%.0f%%"),V*100)); })] ];
            Rows->AddSlot().AutoHeight().Padding(0,4,0,14)
            [ SNew(SSlider).MinValue(I==4 ? 70.f:I==3 ? .25f:0.f).MaxValue(I==4 ? 110.f:I==3 ? 3.f:1.f).StepSize(I==4 ? 1.f:.05f).RequiresControllerLock(false)
              .SliderBarColor(KMStoryUI::Rule).SliderHandleColor(KMStoryUI::Accent).Value_Lambda([this,I]() { return Value(I); })
              .OnValueChanged_Lambda([this,I](float V) { if(Settings.IsValid()) Settings->SetValue(I,V); })
              .OnMouseCaptureEnd_Lambda([this]() { Save(); }).OnControllerCaptureEnd_Lambda([this]() { Save(); }) ];
        }
        Rows->AddSlot().AutoHeight().Padding(0,2,0,14)[SNew(STextBlock).Font(Font).ColorAndOpacity(KMStoryUI::Muted).AutoWrapText(true)
            .Text(FText::FromString(TEXT("Tab 이동 · 방향키 조절 · Esc 계속\n음량을 꺼도 소리 자막과 불빛 단서는 유지됩니다.")))];
        Rows->AddSlot().AutoHeight().Padding(0,0,0,12)[SNew(STextBlock).Font(Font).ColorAndOpacity(KMStoryUI::Muted).Text_Lambda([this]()
        {
            return FText::FromString(!Settings.IsValid() ? TEXT("설정을 사용할 수 없습니다."):Settings->HasSaveError() ? TEXT("저장 실패 · 아래 저장 재시도로 다시 시도하세요."):Settings->IsDirty() ? TEXT("변경 즉시 적용 · 닫을 때 저장"):TEXT("설정이 저장됩니다."));
        })];
        Rows->AddSlot().AutoHeight()[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,6,0)[Button(TEXT("계속"),[this]() { Save(); Resume.ExecuteIfBound(); return FReply::Handled(); })]
            +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,6,0)[Button(TEXT("기본값"),[this]() { if(Settings.IsValid()) Settings->ResetPreferences(); return FReply::Handled(); })]
            +SHorizontalBox::Slot().FillWidth(1)[Button(TEXT("저장 재시도"),[this]() { Save(); return FReply::Handled(); })]];
        if(bCanRestore)
            Rows->AddSlot().AutoHeight().Padding(0,10,0,0)[Button(TEXT("저장 지점부터 다시"),[this]() { Save(); Restore.ExecuteIfBound(); return FReply::Handled(); })];
        Rows->AddSlot().AutoHeight().Padding(0,10,0,0)[Button(TEXT("게임 종료"),[this]() { Save(); Quit.ExecuteIfBound(); return FReply::Handled(); })];
        Rows->AddSlot().AutoHeight().Padding(0,14,0,0)[SNew(STextBlock)
            .Font(KMStoryUI::Font(14)).ColorAndOpacity(KMStoryUI::Muted).AutoWrapText(true)
            .Text(FText::FromString(TEXT("인물 모델 · Microsoft Rocketbox © 2020 Microsoft (MIT)")))];
    }
    virtual bool SupportsKeyboardFocus() const override { return true; }
    virtual FReply OnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Event) override
    {
        if(Event.GetKey()==EKeys::Escape) { Save(); Resume.ExecuteIfBound(); return FReply::Handled(); }
        return FReply::Unhandled();
    }
private:
    TWeakObjectPtr<UKMStorySettingsSubsystem> Settings;
    FSimpleDelegate Resume,Restore,Quit;
    FSlateFontInfo Font,TitleFont;
    bool bCanRestore=false;
    float Value(int I) const { return Settings.IsValid() ? Settings->GetValue(I):1.f; }
    void Save() { if(Settings.IsValid()) Settings->SavePreferences(); }
    TSharedRef<SWidget> Button(const TCHAR* Label,TFunction<FReply()> Callback)
    {
        return SNew(SButton).ButtonStyle(&KMPhoneStyle::ButtonStyle()).HAlign(HAlign_Center).ContentPadding(FMargin(8,10)).OnClicked_Lambda(MoveTemp(Callback))
            [SNew(STextBlock).Text(FText::FromString(Label)).Font(Font).ColorAndOpacity(KMStoryUI::Ink)];
    }
};
}
TSharedRef<SWidget> MakeStorySettingsMenu(UKMStorySettingsSubsystem* Settings,FSimpleDelegate Resume,FSimpleDelegate Restore,FSimpleDelegate Quit,bool CanRestore)
{
    return SNew(SKMStorySettingsMenu).Settings(Settings).Resume(Resume).Restore(Restore).Quit(Quit).CanRestore(CanRestore);
}
