#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "KMQuestFlow.h"
#include "KMStoryMessenger.generated.h"

USTRUCT(BlueprintType)
struct FKMMessageFact
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Fact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 Value=1;
};
USTRUCT(BlueprintType)
struct FKMMessageReply
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName LabelKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName SentTextKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FName> ResponseKeys;
 // Communication only. Physical arrival/delivery facts must never be listed here.
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMMessageFact> AcknowledgedFacts;
};
USTRUCT(BlueprintType)
struct FKMMessageRow : public FTableRowBase
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 Night=1;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 Order=0;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Thread;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ContactKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName TimeKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FName> IncomingKeys;
 // A player-selected photo can precede the contact's reply in this row.
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName OutgoingAttachmentKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ReadFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> ReceiveConditions;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ReceiveQuest;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,meta=(ClampMin="0",Units="s")) float ReceiveDelaySeconds=1.2f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bNotify=true;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bOpenOnReceive=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bSuppressResolvedBeforeReceive=true;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bRequireExplicitConfirmation=true;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ReplyQuest;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> ReplyConditions;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> ResolvedConditions;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ResolvedKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMMessageReply> Replies;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> ActionCompleteConditions;
 // Actual arrival in a later Rev3 night can conclude a travel-only action.
 // Zero disables this; never use it for an undelivered item or an NPC rescue.
 UPROPERTY(EditAnywhere,BlueprintReadWrite,meta=(ClampMin="0",ClampMax="3")) int32 ActionCompleteOnNight=0;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bAnyActionComplete=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ActionPendingKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ActionCompleteKey;
};
UCLASS(BlueprintType)
class KILLMOS_API UKMMessengerDefinition : public UDataAsset
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,BlueprintReadOnly) TObjectPtr<UDataTable> Messages;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FName> AllowedCommunicationFacts;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FName> BlockedQuests;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName TitleKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ControlsKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName CloseKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ConfirmKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName EmptyKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ReadKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName UnreadKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName SentKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ConfirmedKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName NotificationKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName PendingConfirmationKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,meta=(ClampMin="18",ClampMax="32")) int32 FontSize=24;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FLinearColor Background=FLinearColor(.035,.055,.065,1);
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FLinearColor IncomingColor=FLinearColor(.12,.17,.19,1);
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FLinearColor OutgoingColor=FLinearColor(.12,.29,.25,1);
};
USTRUCT(BlueprintType)
struct FKMMessageState
{
 GENERATED_BODY()
 UPROPERTY(BlueprintReadOnly) bool bRead=false;
 UPROPERTY(BlueprintReadOnly) bool bSent=false;
 UPROPERTY(BlueprintReadOnly) bool bResponseSeen=false;
 UPROPERTY(BlueprintReadOnly) bool bAcknowledged=false;
 UPROPERTY(BlueprintReadOnly) bool bActionComplete=false;
 UPROPERTY(BlueprintReadOnly) bool bResolved=false;
 UPROPERTY(BlueprintReadOnly) int32 ReplyIndex=INDEX_NONE;
};
UCLASS()
class KILLMOS_API UKMMessengerSession : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 UPROPERTY() TMap<FName,FKMMessageState> History;
};

UCLASS(ClassGroup=(KillMos),Blueprintable,meta=(BlueprintSpawnableComponent))
class KILLMOS_API UKMStoryMessengerComponent : public UActorComponent
{
 GENERATED_BODY()
public:
 UKMStoryMessengerComponent();
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Messenger") TObjectPtr<UKMMessengerDefinition> Definition;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Messenger") FName SelectedThread;
 UFUNCTION(BlueprintPure) bool IsOpen() const { return View.IsValid(); }
 UFUNCTION(BlueprintCallable) void Toggle();
 UFUNCTION(BlueprintCallable) void Close();
 UFUNCTION(BlueprintPure) int32 UnreadCount() const;
 UFUNCTION(BlueprintPure) bool GetMessageState(FName Id,FKMMessageState& State) const;
 UFUNCTION(BlueprintPure) bool CanReply(FName Id) const;
 UFUNCTION(BlueprintImplementableEvent) void MessageReceived(FName Id);
 UFUNCTION(BlueprintImplementableEvent) void MessageRead(FName Id);
 UFUNCTION(BlueprintImplementableEvent) void ReplyAcknowledged(FName Id,int32 Index);
 // These are UI operations; no arbitrary quest facts can be supplied by the caller.
 UFUNCTION(BlueprintCallable) bool MarkRead(FName Id);
 UFUNCTION(BlueprintCallable) bool SendReply(FName Id,int32 Index);
 UFUNCTION(BlueprintCallable) bool MarkResponseSeen(FName Id);
 UFUNCTION(BlueprintCallable) bool Acknowledge(FName Id);
 UFUNCTION(BlueprintCallable) void SelectThread(FName Id);
 FName ActiveReply() const;
 TArray<FName> Threads() const;
 TArray<FName> Messages(FName Thread) const;
 const FKMMessageRow* Row(FName Id) const;
 FString Text(FName Key,const FString& Fallback=FString()) const;
 FString Badge() const;
 bool HandlePhoneKey(const struct FKeyEvent& Event);
 bool ShareAttachment(FName Id);
 FVector4 ScreenFraction() const;
#if !UE_BUILD_SHIPPING
 TOptional<FVector2D> ReviewReplyClickPoint() const;
#endif
 bool WantsAttention(FName Id) const;
 static int32 LiveViewCount();
 int32 Revision=0;
 int32 ScrollRevision=0;
 virtual void TickComponent(float Dt,ELevelTick TickType,FActorComponentTickFunction* TickFunction) override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
 TSharedPtr<class SWidget> View;
 UPROPERTY() TObjectPtr<class USoundBase> NotificationSound;
 double LastNotificationTime=-1.0;
 FName PendingAutoOpen;
 double AutoOpenAt=0;
 bool bAutoOpenLineShown=false;
 bool bValidated=false,bValid=false;
 TMap<FName,double> EligibleSince;
 UFUNCTION() void QuestCompleted(FName Id);
 void RefreshMessages();
 void PlayNotification();
 bool Validate();
 bool CanOpen() const;
 UKMMessengerSession* Session() const;
};
