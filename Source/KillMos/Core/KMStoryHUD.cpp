#include "KMStoryCharacter.h"
#include "KMWednesdayNoiseRoom.h"
#include "KMTuesdayDing.h"
#include "KMStoryMessenger.h"
#include "KMPhoneDocuments.h"
#include "KMStoryMode.h"
#include "KMStoryUIStyle.h"
#include "KMStorySettings.h"
#include "KMCommuteAuthoring.h"
#include "KMQuestFlow.h"
#include "KMQuestScenes.h"
#include "KMStoryStageSettings.h"
#include "KMStoryActors.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "CanvasItem.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Fonts/FontMeasure.h"

namespace
{
    struct FWeekdayStamp
    {
        FString Text;
        bool bIntro=true;
    };

    FWeekdayStamp GetWeekdayStamp(const AKMStoryMode& Mode,FName Level)
    {
        if(!Mode.UsesQuestDefinition())return {};
        const auto& Flow=*Mode.QuestFlow;
        const TCHAR* Day=nullptr;
        const TCHAR* Period=TEXT("아침");
        int32 Minutes=0;
        bool bIntro=true;
        if(Level==TEXT("L_Week35Sunday") || Level==TEXT("L_Week35SundayFold"))
        {
            Day=TEXT("일요일");
            Period=TEXT("오후");
            if(Level==TEXT("L_Week35SundayFold") || Flow.GetFact(TEXT("sun.shop.night"))>0)
            { Minutes=21*60+18; bIntro=false; }
        }
        else if(Level==TEXT("L_Week35Monday"))
        {
            Day=TEXT("월요일");
            if(Flow.GetFact(TEXT("mon.laundry.night"))>0)Minutes=22*60+8;
            else if(Flow.GetFact(TEXT("mon.laundry.evening_at_home"))>0)Period=TEXT("저녁");
        }
        else if(Level==TEXT("L_Week35Tuesday"))
        { Day=TEXT("화요일"); Minutes=Flow.GetFact(TEXT("ding.clock")); }
        else if(Level==TEXT("L_Wednesday"))
        { Day=TEXT("수요일"); Minutes=Flow.GetFact(TEXT("wed.clock")); }
        else if(Level==TEXT("L_Thursday"))
        { Day=TEXT("목요일"); Period=TEXT("밤"); }
        else if(Level==TEXT("L_Friday"))
        { Day=TEXT("금요일"); Period=Flow.GetFact(TEXT("fri.present"))>0 ? TEXT("밤"):TEXT("낮"); }
        else if(Level==TEXT("L_Saturday"))
        { Day=TEXT("토요일"); Period=TEXT("낮"); }
        if(!Day)return {};
        const FString Time=Minutes>0 ? FString::Printf(TEXT("%02d:%02d"),Minutes/60,Minutes%60):FString(Period);
        return {FString::Printf(TEXT("%s  ·  %s"),Day,*Time),bIntro};
    }

    struct FTrackerStep
    {
        FString Text;
        bool bCompleted;
    };

    bool GetLaundryTracker(const AKMStoryMode& Mode,TArray<FTrackerStep,TInlineAllocator<6>>& Steps)
    {
        if(!Mode.UsesQuestDefinition())return false;
        const auto& Flow=*Mode.QuestFlow;
        const bool bDraining=Flow.IsQuestActive(TEXT("mon.laundry.drain"));
        const bool bExiting=Flow.IsQuestActive(TEXT("mon.laundry.exit"));
        if(!bDraining && !bExiting && !Flow.IsQuestActive(TEXT("mon.laundry.valve")))return false;

        const auto Add=[&](FName Key,const TCHAR* Fallback,bool bCompleted=false)
        {
            Steps.Add({Mode.GetStoryText(Key,Fallback),bCompleted});
        };
        const bool bEntered=Flow.GetFact(TEXT("mon.laundry.entered"))>0;
        const bool bInside=Flow.GetFact(TEXT("mon.laundry.locked"))>0 || bDraining || bExiting;
        if(!bInside)
        {
            if(bEntered)Add(TEXT("week35.mon.laundry.tracker.reenter"),TEXT("세탁실로 다시 들어가기"));
            else Add(TEXT("week35.mon.laundry.tracker.enter"),TEXT("본관 1층 공용 세탁실로 이동"));
            return true;
        }

        Add(TEXT("week35.mon.laundry.tracker.enter"),TEXT("본관 1층 공용 세탁실로 이동"),true);
        const bool bMounted=Flow.GetFact(TEXT("mon.laundry.mounted"))>0 || bDraining || bExiting;
        const bool bHasHandle=bMounted || Flow.GetFact(TEXT("mon.laundry.handle"))>0;
        if(!bHasHandle && Flow.GetFact(TEXT("mon.laundry.find_valve"))==0)
        {
            Add(TEXT("week35.mon.laundry.tracker.inspect"),TEXT("물이 새는 곳 확인하기"));
            return true;
        }
        Add(TEXT("week35.mon.laundry.tracker.find"),TEXT("밸브를 찾으시오"),bHasHandle);
        if(!bHasHandle && Flow.GetFact(TEXT("mon.laundry.socket_seen"))>0)
            Add(TEXT("week35.mon.laundry.tracker.search_washer"),TEXT("멈춘 세탁기에서 예비 손잡이 찾기"));
        if(bHasHandle)Add(TEXT("week35.mon.laundry.tracker.mount"),TEXT("빈 밸브에 손잡이 끼우기"),bMounted);
        if(bMounted)
        {
            const int32 Turns=FMath::Clamp(Flow.GetFact(TEXT("mon.laundry.turns")),0,3);
            const FString Pattern=Mode.GetStoryText(TEXT("week35.mon.laundry.tracker.turn"),TEXT("밸브 잠그기  {0}/3"));
            Steps.Add({FString::Format(*Pattern,{Turns}),bDraining || bExiting});
        }
        if(bExiting)Add(TEXT("week35.mon.laundry.tracker.exit"),TEXT("문을 열고 세탁실에서 나오기"));
        else if(bDraining)Add(TEXT("week35.mon.laundry.tracker.drain"),TEXT("물이 빠질 때까지 기다리기"));
        return true;
    }

    FString GetDingTracker(const AKMStoryMode& Mode,TArray<FTrackerStep,TInlineAllocator<6>>& Steps)
    {
        if(!Mode.UsesQuestDefinition())return FString();
        const auto& Flow=*Mode.QuestFlow;
        struct FEntry { const TCHAR* Quest; const TCHAR* Key; };
        const auto AddGroup=[&](std::initializer_list<FEntry> Entries,const TCHAR* Title)
        {
            for(const FEntry& Entry:Entries)
            {
                if(!Flow.IsQuestComplete(Entry.Quest) && !Flow.IsQuestActive(Entry.Quest))break;
                Steps.Add({Mode.GetStoryText(Entry.Key,FString()),Flow.IsQuestComplete(Entry.Quest)});
                if(Flow.IsQuestActive(Entry.Quest))return Mode.GetStoryText(Title,FString());
            }
            Steps.Reset();
            return FString();
        };
        FString Title=AddGroup({{TEXT("ding.day.pick"),TEXT("week35.ding.day.pick.goal")},
            {TEXT("ding.day.label"),TEXT("week35.ding.day.label.goal")},
            {TEXT("ding.day.give"),TEXT("week35.ding.day.give.goal")}},TEXT("week35.ding.day.parcel.title"));
        if(!Title.IsEmpty())return Title;
        Title=AddGroup({{TEXT("ding.day.note"),TEXT("week35.ding.day.note.goal")},
            {TEXT("ding.day.basket"),TEXT("week35.ding.day.basket.goal")}},TEXT("week35.ding.day.203.title"));
        if(!Title.IsEmpty())return Title;
        return AddGroup({{TEXT("ding.day.rules"),TEXT("week35.ding.day.rules.goal")},
            {TEXT("ding.evening"),TEXT("week35.ding.evening.goal")}},TEXT("week35.ding.night.title"));
    }
}

void AKMStoryHUD::DrawWeekdayHeader(const FString& Stamp,float W,float H,bool bIntro)
{
    if(Stamp.IsEmpty())return;
    const double Now=GetWorld()->GetRealTimeSeconds();
    if(WeekdayHeaderLastFrame>=0. && WeekdayHeaderAge<1.70f)
        WeekdayHeaderAge+=static_cast<float>(FMath::Clamp(Now-WeekdayHeaderLastFrame,0.,.10));
    WeekdayHeaderLastFrame=Now;
    const float Slide=bIntro ? FMath::SmoothStep(.92f,1.70f,WeekdayHeaderAge):1.f;
    const float Opacity=bIntro ? FMath::SmoothStep(0.f,.22f,WeekdayHeaderAge):1.f;
    const int32 Size=FMath::RoundToInt(FMath::Lerp(57.f,22.f,Slide));
    const FVector2D Padding(FMath::Lerp(22.f,12.f,Slide),FMath::Lerp(9.f,4.f,Slide));
    const FVector2D Card(Measure(Stamp,Size,true).X+Padding.X*2.f,LineHeight(Size,true)+Padding.Y*2.f);
    const FVector2D Mid((FVector2D(W,H)-Card)*.5f);
    const FVector2D TopLeft=FMath::Lerp(Mid,FVector2D(24.f,18.f),Slide);
    Panel(KMStoryUI::Surface.CopyWithNewOpacity(.84f*Opacity),TopLeft.X,TopLeft.Y,Card.X,Card.Y);
    Text(Stamp,TopLeft+Padding,Size,KMStoryUI::Ink.CopyWithNewOpacity(Opacity),true);
}

FVector2D AKMStoryHUD::Measure(const FString& Value,int Size,bool bHeading)
{
    const auto Info=KMStoryUI::Font(FMath::RoundToInt(Size*HudScale),bHeading);
    return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Value,Info)/HudScale;
}
float AKMStoryHUD::LineHeight(int Size,bool bHeading)
{
    return FMath::Max(Size*1.45f,float(Measure(TEXT("가Ag"),Size,bHeading).Y)+4.f);
}
void AKMStoryHUD::Text(const FString& Value,FVector2D Pos,int Size,FLinearColor Color,bool bHeading,bool bShadow)
{
    if(Value.IsEmpty())return;
    if(!CanvasRuntimeFont)
    {
        CanvasRuntimeFont=NewObject<UFont>(this);
        CanvasRuntimeFont->FontCacheType=EFontCacheType::Runtime;
    }
    FCanvasTextItem Item(Pos*HudScale,FText::FromString(Value),KMStoryUI::Font(FMath::RoundToInt(Size*HudScale),bHeading),Color);
    // Canvas needs a UFont to choose its runtime path, which draws with the given Slate typeface.
    Item.Font=CanvasRuntimeFont;
    if(bShadow)Item.EnableShadow(FLinearColor::Black);
    Canvas->DrawItem(Item);
}
void AKMStoryHUD::Panel(FLinearColor Color,float X,float Y,float W,float H)
{
    DrawRect(Color,X*HudScale,Y*HudScale,W*HudScale,H*HudScale);
}
TArray<FString> AKMStoryHUD::Wrap(const FString& Value,int Size,float Width,bool bHeading)
{
    TArray<FString> Lines;
    FString Current;
    for(TCHAR C:Value)
    {
        if(C==TEXT('\r')) continue;
        if(C==TEXT('\n')) { Lines.Add(Current); Current.Empty(); continue; }
        if(Current.IsEmpty() && C==TEXT(' ')) continue;
        const FString Candidate=Current+FString::Chr(C);
        if(!Current.IsEmpty() && Measure(Candidate,Size,bHeading).X>Width)
        {
            int Space=INDEX_NONE;
            if(Current.FindLastChar(TEXT(' '),Space) && Space>Current.Len()/2)
            { Lines.Add(Current.Left(Space)); Current=Current.Mid(Space+1)+FString::Chr(C); }
            else { Lines.Add(Current.TrimEnd()); Current=FString::Chr(C); }
        }
        else Current=Candidate;
    }
    if(!Current.IsEmpty()) Lines.Add(Current.TrimEnd());
    return Lines;
}
float AKMStoryHUD::WrappedText(const FString& Value,FVector2D Pos,int Size,float Width,FLinearColor Color,bool bHeading)
{
    const TArray<FString> Lines=Wrap(Value,Size,Width,bHeading);
    const float Step=LineHeight(Size,bHeading);
    for(int I=0; I<Lines.Num(); ++I) Text(Lines[I],Pos+FVector2D(0,I*Step),Size,Color,bHeading);
    return Lines.Num()*Step;
}
void AKMStoryHUD::DrawChoices(const FString& Question,TConstArrayView<FString> Options,float W,float H)
{
    using namespace KMStoryUI;
    constexpr int32 TitleSize=24, OptionSize=20, KeySize=16;
    constexpr float Left=32.f, Inset=18.f, KeyWidth=19.f, Gutter=12.f, RowPadding=5.f;
    const float Width=FMath::Min(W-2*Left,460.f);
    const float OptionX=Left+Inset+KeyWidth+Gutter;
    const float OptionWidth=Left+Width-Inset-OptionX;
    const auto TitleLines=Wrap(Question,TitleSize,Width-2*Inset,true);
    const float TitleLineHeight=TitleSize*1.7f, OptionLineHeight=OptionSize*1.8f;
    const float HeadingHeight=TitleLines.Num()*TitleLineHeight+(TitleLines.IsEmpty()?0.f:12.f);
    TArray<TArray<FString>,TInlineAllocator<5>> Rows;
    float Height=2*Inset+HeadingHeight;
    for(const FString& Option:Options)
    {
        auto& Lines=Rows.Add_GetRef(Wrap(Option,OptionSize,OptionWidth));
        Height+=FMath::Max(1,Lines.Num())*OptionLineHeight+2*RowPadding;
    }
    const float Top=FMath::Max(16.f,H-Height-44.f);
    Panel(KMStoryUI::Surface.CopyWithNewOpacity(.94f),Left,Top,Width,Height);
    Panel(Rule,Left,Top,Width,1.f);
    Panel(Accent,Left,Top,54.f,2.f);
    float Y=Top+Inset;
    for(const FString& Line:TitleLines)
    {
        Text(Line,{Left+Inset,Y},TitleSize,Ink,true);
        Y+=TitleLineHeight;
    }
    Y=Top+Inset+HeadingHeight;
    for(int32 I=0;I<Rows.Num();++I)
    {
        Panel(Rule.CopyWithNewOpacity(.72f),Left+Inset,Y,Width-2*Inset,1.f);
        Y+=RowPadding;
        const FString Key=FString::FromInt(I+1);
        Text(Key,{Left+Inset+(KeyWidth-Measure(Key,KeySize).X)*.5f,Y+3.f},KeySize,Accent);
        for(const FString& Line:Rows[I])
        {
            Text(Line,{OptionX,Y},OptionSize,Ink);
            Y+=OptionLineHeight;
        }
        if(Rows[I].IsEmpty())Y+=OptionLineHeight;
        Y+=RowPadding;
    }
}
void AKMStoryHUD::DrawHUD()
{
    Super::DrawHUD();
    if(!Canvas || !PlayerOwner) return;
    const auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    const float Death=Mode ? Mode->DeathScreenOpacity():0.f;
    if(Death<.999f)DrawStoryHUD();
    if(Death>0.f)DrawDeathCard(*Mode,Death);
}

void AKMStoryHUD::DrawDeathCard(const AKMStoryMode& Mode,float Opacity)
{
    HudScale=FMath::Max(.75f,FMath::Min(Canvas->ClipX/1280.f,Canvas->ClipY/720.f));
    const float W=Canvas->ClipX/HudScale,H=Canvas->ClipY/HudScale;
    const float Age=Mode.DeathScreenAge();
    // A red flash hides the moment of capture and any teleport, then settles into black.
    const float Flash=1.f-FMath::SmoothStep(0.f,.6f,Age);
    const FLinearColor Ground=FMath::Lerp(FLinearColor(.004f,0.f,0.f),FLinearColor(.42f,.02f,.012f),Flash);
    DrawRect(Ground.CopyWithNewOpacity(Opacity),0,0,Canvas->ClipX,Canvas->ClipY);
    const float Words=FMath::SmoothStep(.5f,1.15f,Age)*Opacity;
    if(Words<=0.f)return;
    const FLinearColor Blood(.66f,.075f,.05f);
    const FString Heading=Mode.GetStoryText(TEXT("death.heading"),TEXT("사 망"));
    constexpr int32 HeadingSize=20, CauseSize=34, RespawnSize=18;
    const float Middle=H*.46f;
    const FVector2D HeadingExtent=Measure(Heading,HeadingSize,true);
    Text(Heading,{(W-HeadingExtent.X)*.5f,Middle-LineHeight(CauseSize)*.5f-HeadingExtent.Y-22.f},
        HeadingSize,Blood.CopyWithNewOpacity(Words),true,false);
    const auto Lines=Wrap(Mode.DeathCause,CauseSize,FMath::Min(W-96.f,820.f),true);
    float Y=Middle-Lines.Num()*LineHeight(CauseSize,true)*.5f;
    for(const FString& Line:Lines)
    {
        Text(Line,{(W-Measure(Line,CauseSize,true).X)*.5f,Y},CauseSize,KMStoryUI::Ink.CopyWithNewOpacity(Words),true,false);
        Y+=LineHeight(CauseSize,true);
    }
    Panel(Blood.CopyWithNewOpacity(Words*.7f),W*.5f-34.f,Y+12.f,68.f,1.f);
    // The restart point appears a beat later so the cause is read first.
    const float Later=FMath::SmoothStep(1.25f,1.8f,Age)*Opacity;
    if(Later>0.f && !Mode.DeathRespawn.IsEmpty())
        Text(Mode.DeathRespawn,{(W-Measure(Mode.DeathRespawn,RespawnSize).X)*.5f,Y+30.f},RespawnSize,
            KMStoryUI::Muted.CopyWithNewOpacity(Later),false,false);
}

void AKMStoryHUD::DrawStoryHUD()
{
    if(const auto* Capture=Cast<AKMTuesdayDing>(PlayerOwner->GetViewTarget()))
    {
        Capture->DrawCaptureHands(*Canvas);
        return;
    }
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    auto* Player=Cast<AKMStoryCharacter>(PlayerOwner->GetPawn());
    if(!Mode || !Player) return;
    // Use the actual viewport, not the 3D render resolution/screen percentage.
    // Fonts and panels retain their proportions when the window resolution changes.
    HudScale=FMath::Max(.75f,FMath::Min(Canvas->ClipX/1280.f,Canvas->ClipY/720.f));
    const float W=Canvas->ClipX/HudScale,H=Canvas->ClipY/HudScale;
    const float WorldUiWidth=Player->IsPhoneVisible()?W*.65f:W;
    const FLinearColor& Cream=KMStoryUI::Ink;
    const FLinearColor& Muted=KMStoryUI::Muted;
    const FLinearColor& Surface=KMStoryUI::Surface;
    const FLinearColor& Accent=KMStoryUI::Accent;
    const FLinearColor& Rule=KMStoryUI::Rule;
    const bool Talking=Mode->ActiveConversation.IsValid();
    const FName CurrentLevel(*UGameplayStatics::GetCurrentLevelName(this,true));
    if(WeekdayHeaderMap!=CurrentLevel)
    {
        WeekdayHeaderMap=CurrentLevel;
        WeekdayHeaderLastFrame=-1.;
        WeekdayHeaderAge=0.f;
    }
    const FWeekdayStamp Weekday=GetWeekdayStamp(*Mode,CurrentLevel);
    if(Player->HasLaundryRuleNote())
    {
        const FString Title=Mode->GetStoryText(TEXT("week35.mon.laundry.shelf_note_title"),TEXT("세탁기 고장 시"));
        const FString Caution=Mode->GetStoryText(TEXT("week35.mon.laundry.shelf_note"),
            TEXT("물이 넘치거나 전원을 껐는데도 드럼 안에서 움직임이 보이면 급수 밸브부터 잠그세요."));
        const FString Spare=Mode->GetStoryText(TEXT("week35.mon.laundry.shelf_note_spare"),
            TEXT("밸브에 손잡이가 없으면 안쪽에 세워 둔 멈춘 세탁기에서 예비 손잡이를 꺼내 쓰세요."));
        constexpr float Inset=34.f;
        constexpr int32 BodySize=23;
        const float Width=FMath::Min(W-48.f,620.f);
        const float BodyWidth=Width-2*Inset;
        const TArray<FString> Instructions[]={Wrap(Caution,BodySize,BodyWidth),Wrap(Spare,BodySize,BodyWidth)};
        const float Step=LineHeight(BodySize);
        const float Height=155.f+(Instructions[0].Num()+Instructions[1].Num())*Step;
        const float Left=(W-Width)*.5f,Top=(H-Height)*.5f;
        const FLinearColor Paper(.89f,.82f,.68f,1.f),Print(.15f,.115f,.081f,1.f);
        Panel(FLinearColor(0,0,0,.47f),0,0,W,H);
        Panel(FLinearColor(0,0,0,.37f),Left+4,Top+6,Width,Height);
        Panel(Paper,Left,Top,Width,Height);
        Text(Title,{Left+Inset,Top+22},30,Print,true,false);
        Panel(Print.CopyWithNewOpacity(.3f),Left+Inset,Top+76,BodyWidth,1);
        float Y=Top+89.f;
        for(const auto& Paragraph:Instructions)
        {
            for(const FString& Line:Paragraph)
            {
                Text(Line,{Left+Inset,Y},BodySize,Print,false,false);
                Y+=Step;
            }
            Y+=16.f;
        }
        Text(TEXT("F / Esc · 쪽지 내려놓기"),{Left+Inset,Top+Height-38},17,Print,false,false);
        return;
    }
    if(const auto* Choice=Cast<AKMQuestChoice>(Mode->ActiveConversation.Get()); Choice && Choice->WaitingForChoice())
    {
        TArray<FString,TInlineAllocator<5>> Options;
        for(int32 I=0; I<Choice->Replies.Num(); ++I)
            Options.Add(Choice->OptionText(Mode,I));
        DrawChoices(Choice->QuestionText(Mode),Options,W,H);
        return;
    }
    if(const auto* Shop=Cast<AKMQuestShop>(Mode->ActiveConversation.Get()))
    {
        const FString Balance=Shop->BalanceText(Mode);
        const float Width=Measure(Balance,22).X+38.f;
        Panel(Surface.CopyWithNewOpacity(.95f),WorldUiWidth-Width-24.f,24.f,Width,46.f);
        Text(Balance,{WorldUiWidth-Width-5.f,30.f},22,Cream);
    }
    if(Mode->bAuthoredEndingComplete)
    {
        DrawWeekdayHeader(Weekday.Text,W,H,Weekday.bIntro);
        const FString Title=Mode->GetStoryText(Mode->AuthoredEndingTitleKey,FString());
        Panel(Surface.CopyWithNewOpacity(.86f),0,H-124,W,124);
        Text(Title,{(W-Measure(Title,34,true).X)*.5f,H-106},34,Cream,true);
        Text(Mode->AuthoredEndingId == TEXT("segment.complete") && Mode->AuthoredEndingTitleKey != TEXT("week.final.complete") ? TEXT("Enter · 이 구간 다시하기    Esc · 설정"):
                                                                    TEXT("Enter · 처음부터    Esc · 설정"),{24,H-32},16,Muted);
        return;
    }
    float GoalBottom=24;
    if(!Talking)
    {
        constexpr float Left=24.f;
        const float Top=Weekday.Text.IsEmpty() ? 24.f:18.f+LineHeight(22,true)+16.f;
        const float Width=FMath::Min(372.f,WorldUiWidth*.45f);
        const bool Opening=GetWorld()->GetTimeSeconds()<6.f;
        const FString Goal=Mode->Objective();
        TArray<FTrackerStep,TInlineAllocator<6>> Steps;
        const bool bLaundry=GetLaundryTracker(*Mode,Steps);
        const FString DingTitle=bLaundry ? FString():GetDingTracker(*Mode,Steps);
        if(Steps.IsEmpty() && !Goal.IsEmpty())Steps.Add({Goal,false});
        if(Opening || !Steps.IsEmpty())
        {
            FString Title=!DingTitle.IsEmpty() ? DingTitle:
                bLaundry ? Mode->GetStoryText(TEXT("week35.mon.laundry.tracker.title"),TEXT("공용 세탁실 누수")):
                Opening ? Mode->GetStoryText(Mode->AuthoringTitleKey,FString()):
                Mode->GetStoryText(TEXT("hud.quest.title"),TEXT("현재 목표"));
            if(CurrentLevel==TEXT("L_Week35Tuesday") && Mode->QuestFlow->GetFact(TEXT("ding.clock"))>0)
                Title=Mode->GetStoryText(TEXT("week35.ding.night.title"),TEXT("관리실"));
            constexpr int32 StepSize=17, TitleSize=18;
            const float TitleHeight=Wrap(Title,TitleSize,Width-32,true).Num()*LineHeight(TitleSize,true);
            const int32 First=FMath::Max(0,Steps.Num()-3);
            const float StepStart=Top+12+TitleHeight+12;
            GoalBottom=StepStart+9;
            for(int32 Index=First;Index<Steps.Num();++Index)
                GoalBottom+=Wrap(Steps[Index].Text,StepSize,Width-48).Num()*LineHeight(StepSize)+4;
            Panel(Surface.CopyWithNewOpacity(.84f),Left,Top,Width,GoalBottom-Top);
            Panel(Accent,Left,Top,2.f,GoalBottom-Top);
            Panel(Rule,Left+16,StepStart-6,Width-32,1.f);
            WrappedText(Title,{Left+16,Top+10},TitleSize,Width-32,Cream,true);
            float Y=StepStart;
            for(int32 Index=First;Index<Steps.Num();++Index)
            {
                const auto& Step=Steps[Index];
                const FLinearColor Ink=Step.bCompleted ? Muted:Cream;
                if(Step.bCompleted)
                {
                    DrawLine((Left+17)*HudScale,(Y+12)*HudScale,(Left+20)*HudScale,(Y+15)*HudScale,Muted,1.4f*HudScale);
                    DrawLine((Left+20)*HudScale,(Y+15)*HudScale,(Left+25)*HudScale,(Y+8)*HudScale,Muted,1.4f*HudScale);
                }
                else Panel(Accent,Left+17,Y+11,7,2);
                Y+=WrappedText(Step.Text,{Left+32,Y},StepSize,Width-48,Ink)+4;
            }
        }
        if(Player->CanAct())
        {
            // What is in hand: a carried quest object, a held repair, or the day's authored label.
            FString Held=Mode->GetStoryText(Mode->AuthoringToolLabelKey,FString());
            if(Held==TEXT("주변을 살피자"))Held.Reset();
            if(Player->Tool->IsRepairing()) Held=Mode->GetStoryText(TEXT("hud.tool.tape"),TEXT("테이프"));
            for(TActorIterator<AKMQuestCarryPresentation> I(GetWorld());I;++I) if(I->IsCarrying()) {Held=I->CarryLabel();break;}
            if(!Held.IsEmpty())
                Text(Held,{WorldUiWidth-Measure(Held,18).X-24,84},18,Cream);
        }
    }
    DrawWeekdayHeader(Weekday.Text,W,H,Weekday.bIntro);
    if(!Talking && Mode->AuthoredEndingId.IsNone())
    {
        const FString Badge=Player->Messenger->Badge();
        if(!Badge.IsEmpty() && !Player->IsPhoneVisible())
        {
            const float Bw=FMath::Min(340.f,W*.30f),X=W-Bw-24.f;
            const float Height=Wrap(Badge,17,Bw-28).Num()*LineHeight(17)+22.f;
            Panel(Surface.CopyWithNewOpacity(.92f),X,24,Bw,Height);
            Panel(Accent,X+Bw-2,24,2,Height);
            WrappedText(Badge,{X+14,34},17,Bw-28,Cream);
        }
    }
    FString Controls=Talking ? Mode->GetStoryText(TEXT("dialogue.advance"),TEXT("F · 다음")):
        Mode->GetStoryText(Mode->AuthoringControlsKey,TEXT("WASD 이동 · F 상호작용 · Tab 휴대전화 · Esc 설정"));
    if(!Talking && Player->PhoneDocuments->Definition)
    {Controls.ReplaceInline(TEXT("Tab 수칙"),TEXT("Tab 휴대전화"));Controls.ReplaceInline(TEXT("Tab 확인한 것"),TEXT("Tab 휴대전화"));Controls.ReplaceInline(TEXT("M 연락함"),TEXT("M 문자"));}
    const auto* PlayerSettings=UKMStorySettingsSubsystem::Get(this);
    if(PlayerSettings) Controls=PlayerSettings->DescribeControls(MoveTemp(Controls));
    const float ControlsHeight=Wrap(Controls,16,WorldUiWidth-48).Num()*LineHeight(16);
    float Bottom=H-ControlsHeight-14;
    if(Talking) Text(Controls,{(W-Measure(Controls,16).X)*.5f,Bottom},16,Muted);
    else WrappedText(Controls,{24,Bottom},16,WorldUiWidth-48,Muted);
    Bottom-=12;
    if(!Talking && Player->CanAct() && !Player->IsPhoneVisible() && Mode->AuthoredEndingId.IsNone())
    {
        constexpr float SlotWidth=78.f, SlotHeight=46.f, Gap=6.f;
        const float Start=(W-Player->InventorySlotCount*(SlotWidth+Gap)+Gap)*.5f;
        const float Top=Bottom-SlotHeight;
        for(int32 Index=0;Index<Player->InventorySlotCount;++Index)
        {
            const float X=Start+Index*(SlotWidth+Gap);
            const bool bSelected=Player->IsInventorySlotSelected(Index);
            Panel(bSelected ? Accent:Rule,X,Top,SlotWidth,SlotHeight);
            Panel(Surface.CopyWithNewOpacity(.94f),X+1,Top+1,SlotWidth-2,SlotHeight-2);
            Text(FString::FromInt(Index+1),{X+6,Top+1},12,Muted);
            FString Item;
            switch(Player->InventoryItem(Index))
            {
                case AKMStoryCharacter::EInventoryItem::Extinguisher: Item=TEXT("소화기"); break;
                case AKMStoryCharacter::EInventoryItem::WaterBucket: Item=TEXT("물통"); break;
                case AKMStoryCharacter::EInventoryItem::EmptyBucket: Item=TEXT("빈 물통"); break;
                case AKMStoryCharacter::EInventoryItem::Empty: break;
            }
            if(!Item.IsEmpty())Text(Item,{X+(SlotWidth-Measure(Item,16).X)*.5f,Top+21},16,Cream);
        }
        Bottom=Top-12;
    }
    const auto* Style=Mode->StageSettings.Get();
    const int CaptionFont=FMath::Clamp(FMath::RoundToInt(Style->Number(TEXT("dialogue.fontSize"),28)),22,36);
    const float CaptionWidth=FMath::Min(W-64,Style->Number(TEXT("dialogue.maxWidth"),960));
    if(GetWorld()->GetTimeSeconds()<Mode->SubtitleUntil && !Mode->Subtitle.IsEmpty())
    {
        FString Caption=Mode->Subtitle;
        if(Talking && Style->Bool(TEXT("dialogue.showSpeaker"),true) && !Mode->ActiveConversation->CurrentSpeaker.IsEmpty())
            Caption=Mode->ActiveConversation->CurrentSpeaker+TEXT(": ")+Caption;
        const auto Lines=Wrap(Caption,CaptionFont,CaptionWidth-36);
        const float Height=Lines.Num()*LineHeight(CaptionFont)+12;
        Bottom=FMath::Min(Bottom-Height,H-Style->Number(TEXT("dialogue.bottomMargin"),88)-Height);
        const float Background=FMath::Clamp(Style->Number(TEXT("dialogue.backgroundOpacity"),0),0.f,1.f);
        for(int I=0;I<Lines.Num();++I)
        {
            const float Width=Measure(Lines[I],CaptionFont).X;
            const float X=(W-Width)*.5f,Y=Bottom+I*LineHeight(CaptionFont);
            if(Background>0 && !Lines[I].IsEmpty())
                Panel(Surface.CopyWithNewOpacity(Background),X-12,Y-2,Width+24,LineHeight(CaptionFont)+4);
            Text(Lines[I],{X,Y},CaptionFont,Cream);
        }
        Bottom-=10;
    }
    if(Player->CanAct() && !Talking)
    {
        Panel(Cream,W/2-1,H/2-1,3,3);
        FString Prompt;
        if(Player->HasEquippedWaterBucket() && !Player->IsPhoneVisible())
            for(TActorIterator<AKMWednesdayNoiseRoom> It(GetWorld());It;++It)
                if(It->CanPourWater(*Player))
                {
                    Prompt=Mode->GetStoryText(TEXT("wed.noise.water.use"),TEXT("F · 물 뿌리기"));
                    break;
                }
        if(const auto* Prop=Prompt.IsEmpty() ? Player->FocusedProp():nullptr)
        {
            Prompt=Mode->Prompt(Prop);
            if(const auto* Shop=Cast<AKMQuestShop>(Prop)) Prompt+=TEXT("\n")+Shop->BalanceText(Mode);
        }
        const float Width=FMath::Min(W-80,1000.f);
        if(Mode->QuestFlow->GetFact(TEXT("ding.started"))>0 && !Player->IsPhoneVisible())
        {
            TActorIterator<AKMTuesdayDing> Night(GetWorld());
            if(Night)
            {
                const FString DoorTip=Night->DoorControls(*Player,*Mode);
                if(!DoorTip.IsEmpty())
                {
                    if(!Prompt.IsEmpty())Prompt+=TEXT("\n");
                    Prompt+=DoorTip;
                }
            }
        }
        if(PlayerSettings) Prompt=PlayerSettings->DescribeControls(MoveTemp(Prompt));
        const auto Lines=Wrap(Prompt,21,Width);
        const float Step=LineHeight(21), Height=Lines.Num()*Step;
        const float Y=FMath::Max(GoalBottom+40,FMath::Min(H*.5f+30,Bottom-Height-28));
        // Centre each wrapped line; keep repair feedback above the subtitle stack.
        for(int I=0; I<Lines.Num(); ++I)
        {
            if(Lines[I].IsEmpty())continue;
            const float LineWidth=Measure(Lines[I],21).X;
            const float X=(W-LineWidth)*.5f, LineY=Y+I*Step;
            Panel(Surface.CopyWithNewOpacity(.76f),X-10,LineY-2,LineWidth+20,Step+2);
            Text(Lines[I],{X,LineY},21,Cream);
        }
        if(Player->Tool->RepairProgress()>0)
        { Panel(FLinearColor(.15,.15,.15),W/2-120,Y+Height+8,240,6); Panel(Cream,W/2-120,Y+Height+8,240*Player->Tool->RepairProgress(),6); }
    }
}
