#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "KMStorySave.h"
#include "KMStoryMode.generated.h"

class AKMStoryPropActor;
class AKMStoryEditableProp;
class AKMQuestConversation;
class UKMQuestFlowComponent;
class UKMQuestDefinition;
class UKMStoryStageSettings;
class UAudioComponent;

// Shared runtime for every day of the week: quest flow, interactable props,
// subtitles and sound cues. Day-specific rules live in placed actors and data.
UCLASS()
class KILLMOS_API AKMStoryMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AKMStoryMode();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    // Quest flow
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="KillMos|Quest") TObjectPtr<UKMQuestFlowComponent> QuestFlow;
    UPROPERTY(EditDefaultsOnly,BlueprintReadWrite,Category="KillMos|Quest") TSoftObjectPtr<UKMQuestDefinition> QuestDefinition;
    UFUNCTION(BlueprintPure,Category="KillMos|Quest") bool UsesQuestDefinition() const;
    bool bQuestFlowReady=false;

    // Authored HUD text (CSV keys with fallbacks)
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Authoring") FString AuthoringObjective=TEXT("가까이 다가가 F로 상호작용하자.");
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Authoring") FName AuthoringObjectiveKey;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Authoring") FName AuthoringTitleKey;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Authoring") FName AuthoringControlsKey;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Authoring") FName AuthoringToolLabelKey;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Authoring") FName AuthoringRestartMap;
    // Rule text shown on the phone's rules page.
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Authoring") FName AuthoringNotesKey;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Authoring") FName AuthoringNotesRequiredFact;
    FString Objective() const;
    FString NotesText() const;

    // Endings and per-day review stops
    FName AuthoredEndingId;
    FName AuthoredEndingTitleKey;
    bool bAuthoredEndingComplete=false;
    bool FinishStandaloneDay(FName ExitQuest);
    bool EndsStoryHere(FName ExitQuest) const;

    // Interactable props register themselves here.
    UPROPERTY() TArray<TObjectPtr<AKMStoryPropActor>> Props;
    FString Prompt(const AKMStoryPropActor* Prop) const;
    bool Use(AKMStoryPropActor* Prop);
    bool CanRepair(const AKMStoryPropActor* Prop) const;
    bool CompleteSeal(AKMStoryPropActor* Prop);
    float RepairSecondsFor(const AKMStoryPropActor* Prop) const;
    UFUNCTION(BlueprintCallable,Category="KillMos|Authoring") void ApplyDesignerPlacements();
    // Items an editable prop can hand to the player (tape, spray).
    bool bHasTape=false;
    bool bHasSpray=false;

    // Subtitles and dialogue
    FString Subtitle;
    float SubtitleUntil=0.f;
    TWeakObjectPtr<AKMQuestConversation> ActiveConversation;
    void Say(const FString& Text,float Duration=4.f);
    UFUNCTION(BlueprintPure,Category="KillMos|Text") FString GetStoryText(FName Key,const FString& Fallback) const;
    UFUNCTION(BlueprintCallable,Category="KillMos|Text") void SayStoryText(FName Key,const FString& Fallback,float Duration=4.f);
    UPROPERTY() TObjectPtr<UKMStoryStageSettings> StageSettings;
    void ReloadStageSettings();

    // Sound cues
    void PlayCue(const TCHAR* Name,FVector Location,float Volume=.4f,bool Subjective=false);
    void StopCues();

    // Shared death screen. Day code calls ShowDeath at the moment its capture
    // goes black; the card covers the respawn, names the cause and the restart
    // point, and holds input until it starts to fade.
    void ShowDeath(FName CauseKey,const FString& CauseFallback,FName RespawnKey,const FString& RespawnFallback);
    bool IsDeathScreenActive() const;
    float DeathScreenOpacity() const;
    float DeathScreenAge() const;
    FString DeathCause;
    FString DeathRespawn;
    int32 DeathCount=0;
    static constexpr float DeathHoldSeconds=3.2f;
    static constexpr float DeathFadeSeconds=.9f;

    // Pause-menu restore. Days without a save point keep the default.
    virtual bool HasCheckpointSave() const { return false; }
    virtual void RequestRestore() {}
private:
    float DeathStartedAt=-1.f;
    bool bDeathInputLocked=false;
    UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Cues;
    int32 StepSoundIndex=0;
};

UCLASS(Blueprintable)
class KILLMOS_API AKMStoryAuthoringMode : public AKMStoryMode
{
    GENERATED_BODY()
public:
    AKMStoryAuthoringMode();
};
