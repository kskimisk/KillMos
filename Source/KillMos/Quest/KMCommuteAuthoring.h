#pragma once
#include "CoreMinimal.h"
#include "KMStoryEditableProp.h"
#include "KMStoryMode.h"
#include "KMQuestFlow.h"
#include "KMCommuteAuthoring.generated.h"

// Reusable conversation/inspection point. Narrative content is authored on BP instances.
UCLASS(Blueprintable)
class KILLMOS_API AKMQuestConversation : public AKMStoryEditableProp
{
 GENERATED_BODY()
public:
 AKMQuestConversation();
 // Only catalogued quest documents can register an authored gallery image.
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Phone") FName PhoneSubjectId;
 UPROPERTY(EditAnywhere,Category="KillMos|Phone") bool bRuleBook=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Dialogue") TArray<FName> LineKeys;
 // Optional per-line audition. Content and voice placement are authored on the instance.
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Dialogue") TArray<TObjectPtr<class USoundBase>> LineSounds;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="KillMos|Dialogue") TObjectPtr<AActor> VoiceSource;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Dialogue") float VoiceVolume=.65f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Dialogue") bool bWaitForLineSound=true;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Dialogue") float MinimumAdvanceSeconds=.4f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Dialogue") float DialogueHoldSeconds=120.f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Dialogue",meta=(ClampMin="12",ClampMax="80")) int32 MaxPageCharacters=36;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Dialogue") bool bKeepShortLineOnOnePage=false;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="KillMos|Dialogue") FString CurrentSpeaker;
 // Explicit CSV newlines are page boundaries. Legacy paragraphs are sentence-paginated.
 UFUNCTION(BlueprintPure,Category="KillMos|Dialogue") static TArray<FString> PaginateDialogue(const FString& Text,int32 CharacterLimit=36);
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Dialogue") bool bHideWhenCompleted=false;
 // Optional NPC-initiated greeting. Story order and text remain on the placed BP/DT/CSV.
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Dialogue") bool bAutoStartOnApproach=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Dialogue") bool bLockPlayerMovement=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Dialogue",meta=(ClampMin="30",Units="cm")) float AutoStartRadius=220.f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Presentation") bool bHideInteractionMarker=false;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="KillMos|Presentation") TObjectPtr<AActor> HideAfterCompletion;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="KillMos|Presentation") TObjectPtr<AActor> ShowAfterCompletion;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="KillMos|Presentation") TObjectPtr<AActor> StopSoundAfterCompletion;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="KillMos|Presentation") TArray<TObjectPtr<AActor>> HideActorsAfterCompletion;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="KillMos|Presentation") TArray<TObjectPtr<AActor>> ShowActorsAfterCompletion;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="KillMos|Conditions") TObjectPtr<AActor> RequiredNearbyActor;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Conditions") float RequiredActorDistance=220;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Conditions") FName RequiredInteractionFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Conditions") EKMQuestCompare InteractionFactCompare=EKMQuestCompare::AtLeast;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Conditions") int32 InteractionFactValue=1;
 // Alternative dialogue points can disappear instead of presenting a locked prompt.
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Conditions") bool bHideWhenInteractionFactFails=false;
 UFUNCTION(BlueprintPure,Category="KillMos|Conditions") bool InteractionFactSatisfied(const AKMStoryMode* Mode) const;
 virtual bool UseIndependently(AKMStoryMode* Mode) override;
 virtual FString EditablePrompt() const override;
 virtual void Tick(float Dt) override;
protected:
 void ResetDialogue();
private:
 bool bAutoStarted=false;
 int32 NextLine=0;
 TArray<FString> PendingPages;
 int32 NextPage=0;
 double AdvanceAt=0;
 UPROPERTY(Transient) TObjectPtr<class UAudioComponent> LineAudio;
};

// A written entry can be opened again. Its witness line follows the recorded interview.
UCLASS(Blueprintable)
class KILLMOS_API AKMQuestFieldLog : public AKMQuestConversation
{
 GENERATED_BODY()
public:
 AKMQuestFieldLog();
 UPROPERTY(EditAnywhere, Category="Field log") FName ObservationLineKey;
 UPROPERTY(EditAnywhere, Category="Field log") FName WitnessFact;
 UPROPERTY(EditAnywhere, Category="Field log") TArray<FName> WitnessLineKeys;
 UPROPERTY(EditAnywhere, Category="Field log") FName RereadPromptKey;
 virtual FString EditablePrompt() const override;
 virtual bool UseIndependently(AKMStoryMode* Mode) override;
};

// Presentation follows authored pickup/delivery facts; it does not complete either action.
UCLASS(Blueprintable)
class KILLMOS_API AKMQuestCarryPresentation : public AActor
{
 GENERATED_BODY()
public:
 AKMQuestCarryPresentation();
 virtual void BeginPlay() override;
 virtual void Tick(float Dt) override;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Carry") bool bStartsCarrying=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Carry") FName PickupFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Carry") FName DeliveryFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Carry") FName LabelKey;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="KillMos|Carry") TArray<TObjectPtr<AActor>> SourceActors;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Carry") FVector CameraOffset=FVector(60,30,-32);
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Carry") FRotator CameraRotation=FRotator::ZeroRotator;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Carry",meta=(ClampMin="2",ClampMax="80")) float MaximumDimensionCm=35;
 // Optional floor placement associated with the existing delivery interaction.
 UPROPERTY(EditInstanceOnly,Category="KillMos|Carry") TObjectPtr<AActor> SetDownAnchor;
 UPROPERTY(EditInstanceOnly,Category="KillMos|Carry") FVector SetDownFloorOffset=FVector::ZeroVector;
 UPROPERTY(EditInstanceOnly,Category="KillMos|Carry") float SetDownYaw=0.f;
 UFUNCTION(BlueprintPure,Category="KillMos|Carry") bool IsCarrying() const;
 UFUNCTION(BlueprintPure,Category="KillMos|Carry") FString CarryLabel() const;
private:
 void PrepareSetDown();
 void UpdateSetDown(float DeltaSeconds);
 void SetDownAtRest();
 UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMeshComponent>> Copies;
 UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> SetDownCarton;
 FTransform SetDownStart;
 FTransform SetDownEnd;
 float SetDownElapsed=0.f;
 bool bWasCarrying=false;
 bool bSettingDown=false;
 bool bSetDownAtRest=false;
};

// Base of every day map's game mode: day number, incoming transfer fact and start view.
UCLASS(Blueprintable)
class KILLMOS_API AKMCommutePrototypeMode : public AKMStoryAuthoringMode
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") int32 PrototypeDay=1;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") FName IncomingFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") bool bUsePlayerStartView=false;
 virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
 virtual void BeginPlay() override;
 virtual void Tick(float Dt) override;
 virtual void StartPlay() override;
private:
 bool bApplyStartView=false;
};
