#include "KMStoryMode.h"
#include "KMQuestFlow.h"
#include "KMStoryEditableProp.h"
#include "KMStoryStageSettings.h"
#include "KMStoryActors.h"
#include "KMStorySettings.h"
#include "KMStoryCharacter.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundBase.h"

AKMStoryMode::AKMStoryMode()
{
    QuestFlow=CreateDefaultSubobject<UKMQuestFlowComponent>(TEXT("QuestFlow"));
    PrimaryActorTick.bCanEverTick=true;
    DefaultPawnClass=AKMStoryCharacter::StaticClass();
    HUDClass=AKMStoryHUD::StaticClass();
}

AKMStoryAuthoringMode::AKMStoryAuthoringMode() {}

void AKMStoryMode::BeginPlay()
{
    Super::BeginPlay();
    StageSettings=NewObject<UKMStoryStageSettings>(this);
    StageSettings->Reload();
    if(auto* Definition=QuestDefinition.LoadSynchronous())
        if(!QuestFlow->Configure(Definition)) UE_LOG(LogTemp,Warning,TEXT("KM_QUEST_DEFINITION_REJECTED"));
    ApplyDesignerPlacements();
    bQuestFlowReady=true;
}

void AKMStoryMode::Tick(float Dt)
{
    Super::Tick(Dt);
    if(UsesQuestDefinition() && !UGameplayStatics::IsGamePaused(this)) QuestFlow->Refresh();
    if(bDeathInputLocked && !IsDeathScreenActive())
    {
        bDeathInputLocked=false;
        if(auto* Controller=GetWorld()->GetFirstPlayerController())
        {
            Controller->SetIgnoreMoveInput(false);
            Controller->SetIgnoreLookInput(false);
        }
        UE_LOG(LogTemp,Display,TEXT("KM_DEATH_SCREEN_RELEASE count=%d"),DeathCount);
    }
}

void AKMStoryMode::ShowDeath(FName CauseKey,const FString& CauseFallback,FName RespawnKey,const FString& RespawnFallback)
{
    DeathCause=GetStoryText(CauseKey,CauseFallback);
    DeathRespawn=GetStoryText(RespawnKey,RespawnFallback);
    DeathStartedAt=GetWorld()->GetTimeSeconds();
    ++DeathCount;
    if(!bDeathInputLocked)
        if(auto* Controller=GetWorld()->GetFirstPlayerController())
        {
            Controller->SetIgnoreMoveInput(true);
            Controller->SetIgnoreLookInput(true);
            bDeathInputLocked=true;
        }
    PlayCue(TEXT("Pulse"),FVector::ZeroVector,.62f,true);
    UE_LOG(LogTemp,Display,TEXT("KM_DEATH_SCREEN count=%d cause=%s respawn=%s"),DeathCount,*DeathCause,*DeathRespawn);
}

float AKMStoryMode::DeathScreenAge() const
{
    return DeathStartedAt<0.f ? -1.f:GetWorld()->GetTimeSeconds()-DeathStartedAt;
}

bool AKMStoryMode::IsDeathScreenActive() const
{
    const float Age=DeathScreenAge();
    return Age>=0.f && Age<DeathHoldSeconds+DeathFadeSeconds*.35f;
}

float AKMStoryMode::DeathScreenOpacity() const
{
    const float Age=DeathScreenAge();
    if(Age<0.f)return 0.f;
    if(Age<DeathHoldSeconds)return 1.f;
    return 1.f-FMath::SmoothStep(0.f,DeathFadeSeconds,Age-DeathHoldSeconds);
}

bool AKMStoryMode::UsesQuestDefinition() const
{
    return bQuestFlowReady && QuestFlow && QuestFlow->Definition;
}

bool AKMStoryMode::EndsStoryHere(FName ExitQuest) const
{
    // The playable week runs Sunday to Wednesday (2026-12-03): leaving Wednesday ends the game.
    return UGameplayStatics::GetCurrentLevelName(this, true) == TEXT("L_Wednesday") && ExitQuest == TEXT("wed.out");
}

bool AKMStoryMode::FinishStandaloneDay(FName ExitQuest)
{
    const FString Level = UGameplayStatics::GetCurrentLevelName(this, true);
    const bool bFinal = EndsStoryHere(ExitQuest);
    if (!bFinal)
    {
        if (GetWorld()->WorldType != EWorldType::Game || !FParse::Param(FCommandLine::Get(), TEXT("KMStopAfterDay")))
            return false;
        const bool bDayExit = (Level == TEXT("L_Week35Monday") && ExitQuest == TEXT("mon.laundry.next")) ||
                              (Level == TEXT("L_Week35Tuesday") && ExitQuest == TEXT("ding.exit"));
        if (!bDayExit) return false;
    }

    AuthoredEndingId = TEXT("segment.complete");
    AuthoredEndingTitleKey = bFinal ? FName(TEXT("week.final.complete")) : AuthoredEndingId;
    AuthoringRestartMap = bFinal ? FName(TEXT("/Game/Story/Week35/L_Week35Sunday")) : GetWorld()->GetOutermost()->GetFName();
    bAuthoredEndingComplete = true;
    if (auto* PC = UGameplayStatics::GetPlayerController(this, 0))
    {
        // A bedtime exit can arrive here with the HUD hidden and pawn input disabled.
        if (APawn* Pawn = PC->GetPawn()) Pawn->EnableInput(PC);
        if (PC->PlayerCameraManager) PC->PlayerCameraManager->StopCameraFade();
        if (auto* HUD = PC->GetHUD()) HUD->bShowHUD = true;
    }
    UE_LOG(LogTemp, Display, TEXT("KM_SEGMENT_COMPLETE level=%s quest=%s restart=%s"),
           *Level, *ExitQuest.ToString(), *AuthoringRestartMap.ToString());
    return true;
}

FString AKMStoryMode::Objective() const
{
    if(UsesQuestDefinition())
    {
        QuestFlow->Refresh();
        const FString Quest=QuestFlow->Objective();
        if(!Quest.IsEmpty()) return Quest;
    }
    return GetStoryText(AuthoringObjectiveKey,AuthoringObjective);
}

FString AKMStoryMode::NotesText() const
{
    if(AuthoringNotesKey.IsNone()) return GetStoryText(AuthoringObjectiveKey,AuthoringObjective);
    if(!AuthoringNotesRequiredFact.IsNone() && (!QuestFlow || QuestFlow->GetFact(AuthoringNotesRequiredFact)<=0))
        return Objective();
    return GetStoryText(AuthoringNotesKey,AuthoringObjective);
}

void AKMStoryMode::ApplyDesignerPlacements()
{
    // Independent props are the real interactables. Role markers from the old
    // built-in apartment no longer have anything to bind to and stay hidden.
    TArray<AActor*> Found;
    UGameplayStatics::GetAllActorsOfClass(this,AKMStoryEditableProp::StaticClass(),Found);
    for(AActor* Actor:Found)
    {
        auto* Prop=CastChecked<AKMStoryEditableProp>(Actor);
        if(Prop->IsIndependent()) Props.AddUnique(Prop);
        else { Prop->SetActorHiddenInGame(true); Prop->SetActorEnableCollision(false); }
    }
}

FString AKMStoryMode::Prompt(const AKMStoryPropActor* Prop) const
{
    const auto* Editable=Cast<AKMStoryEditableProp>(Prop);
    return Editable && Editable->IsIndependent() ? Editable->EditablePrompt():FString();
}

bool AKMStoryMode::Use(AKMStoryPropActor* Prop)
{
    auto* Editable=Cast<AKMStoryEditableProp>(Prop);
    return Editable && Editable->IsIndependent() && Editable->UseIndependently(this);
}

bool AKMStoryMode::CanRepair(const AKMStoryPropActor* Prop) const
{
    const auto* Editable=Cast<AKMStoryEditableProp>(Prop);
    return Editable && Editable->IsIndependent() && Editable->CanRepairIndependently(this);
}

bool AKMStoryMode::CompleteSeal(AKMStoryPropActor* Prop)
{
    auto* Editable=Cast<AKMStoryEditableProp>(Prop);
    return CanRepair(Prop) && Editable->CompleteRepair();
}

float AKMStoryMode::RepairSecondsFor(const AKMStoryPropActor* Prop) const
{
    const auto* Editable=Cast<AKMStoryEditableProp>(Prop);
    return Editable ? FMath::Clamp(Editable->RepairSeconds,.1f,30.f):2.5f;
}

void AKMStoryMode::Say(const FString& Text,float Duration)
{
    Subtitle=StageSettings ? StageSettings->OverrideLine(Text):Text;
    SubtitleUntil=GetWorld()->GetTimeSeconds()+Duration;
}

FString AKMStoryMode::GetStoryText(FName Key,const FString& Fallback) const
{
    if(!StageSettings)return Fallback;
    FString Line=Key.IsNone() ? StageSettings->OverrideLine(Fallback):StageSettings->Text(Key.ToString(),Fallback);
    const bool bPlayerLine=Line.RemoveFromStart(TEXT("도윤:")) || Line.RemoveFromStart(TEXT("주인공:"));
    if(!bPlayerLine && !Line.Contains(TEXT("{player}")))return Line;
    const FString Speaker=StageSettings->Text(TEXT("story.player.speaker"),TEXT("주인공"));
    if(bPlayerLine)Line=Speaker+TEXT(":")+Line;
    Line.ReplaceInline(TEXT("{player}"),*Speaker);
    return Line;
}

void AKMStoryMode::SayStoryText(FName Key,const FString& Fallback,float Duration)
{
    // The resolved CSV cell is final; don't translate it again if it happens to
    // equal another row's original text.
    Subtitle=GetStoryText(Key,Fallback);
    SubtitleUntil=GetWorld()->GetTimeSeconds()+Duration;
}

void AKMStoryMode::ReloadStageSettings()
{
    if(StageSettings && StageSettings->Reload())
        Say(TEXT("설정을 다시 읽었다. 대사·목표·진행 요건은 적용됐고, 배치 변경은 새 시작에서 적용된다."),6);
    else
        Say(FString(TEXT("설정 파일을 읽지 못했다. 이전의 유효한 설정을 유지한다."))+TEXT("\n")+(StageSettings ? StageSettings->TextCsvError():FString()),8);
}

void AKMStoryMode::PlayCue(const TCHAR* Name,FVector Location,float Volume,bool Subjective)
{
    const FString CueName(Name);
    const FString Enhanced=CueName==TEXT("Bed") ? TEXT("BedCreak") : CueName==TEXT("WrongBuzz") ? TEXT("WingPass") : CueName==TEXT("Step") ? TEXT("RoomStep") : CueName;
    const FString Path=FString::Printf(TEXT("/Game/Story/A_Story%s.A_Story%s"),*Enhanced,*Enhanced);
    auto* Audio=NewObject<UAudioComponent>(this);
    Audio->bAutoActivate=false; Audio->bAutoDestroy=true;
    Audio->bOverrideAttenuation=true; Audio->bIsUISound=false;
    Audio->bAllowSpatialization=!Subjective;
    Audio->AttenuationOverrides.bAttenuate=!Subjective;
    Audio->AttenuationOverrides.bSpatialize=!Subjective;
    Audio->AttenuationOverrides.NonSpatializedRadiusStart=0;
    Audio->AttenuationOverrides.NonSpatializedRadiusEnd=0;
    Audio->AttenuationOverrides.bEnableOcclusion=!Subjective;
    Audio->AttenuationOverrides.OcclusionVolumeAttenuation=.45f;
    Audio->AttenuationOverrides.OcclusionLowPassFilterFrequency=1400;
    Audio->AttenuationOverrides.OcclusionInterpolationTime=.25f;
    Audio->AttenuationOverrides.AttenuationShapeExtents=FVector(100);
    Audio->AttenuationOverrides.FalloffDistance=700;
    if(Enhanced==TEXT("DoorKnock"))
    {
        Audio->AttenuationOverrides.AttenuationShapeExtents=FVector(60);
        Audio->AttenuationOverrides.FalloffDistance=520;
        Audio->AttenuationOverrides.OcclusionVolumeAttenuation=.6f;
        Audio->AttenuationOverrides.OcclusionLowPassFilterFrequency=1800;
    }
    Audio->RegisterComponent(); Audio->SetWorldLocation(Location);
    Audio->SetSound(LoadObject<USoundBase>(nullptr,*Path));
    if(Enhanced==TEXT("RoomStep"))
    {
        constexpr float Pitches[]={1.f,.975f,1.02f,.99f,1.01f};
        Audio->SetPitchMultiplier(Pitches[StepSoundIndex++%5]);
    }
    if(auto* Settings=UKMStorySettingsSubsystem::Get(this)) Settings->AttachAudio(Audio);
    Audio->SetVolumeMultiplier(Volume); Audio->Play();
    Cues.RemoveAll([](const UAudioComponent* Cue) { return !IsValid(Cue); });
    Cues.Add(Audio);
}

void AKMStoryMode::StopCues()
{
    for(UAudioComponent* Cue:Cues) if(IsValid(Cue)) Cue->Stop();
    Cues.Empty();
    if(auto* Player=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0))) Player->Tool->Cancel();
}
