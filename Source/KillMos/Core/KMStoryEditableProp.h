#pragma once
#include "CoreMinimal.h"
#include "KMStoryActors.h"
#include "KMQuestFlow.h"
#include "KMStoryEditableProp.generated.h"
class AKMStoryMode;
class UStaticMesh;
class UMaterialInterface;
class AKMStoryEditableProp;

UENUM(BlueprintType)
enum class EKMPlacementRole : uint8
{
 Independent, R01, R02, H01, H02, H03, Tape, Spray, BedroomDoor, EntranceDoor, Bed, Lamp, OutsideDoor, Station
};
UENUM(BlueprintType)
enum class EKMEditableAction : uint8 { Repair, Use, Door, TapePickup, SprayPickup };
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FKMEditableCompleted,AKMStoryEditableProp*,Interaction);
DECLARE_MULTICAST_DELEGATE(FKMEditableBlocked);

// Independent instances are the real interactable actor. Role instances were
// placement markers for the removed built-in apartment and stay hidden.
UCLASS(Blueprintable)
class KILLMOS_API AKMStoryEditableProp : public AKMStoryPropActor
{
 GENERATED_BODY()
public:
 AKMStoryEditableProp();
 virtual void OnConstruction(const FTransform& Transform) override;
 virtual void BeginPlay() override;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Placement") EKMPlacementRole PlacementRole=EKMPlacementRole::Independent;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Placement") FName StationId;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Interaction") EKMEditableAction Action=EKMEditableAction::Repair;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Interaction") FText InteractionText;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Interaction") FText CompletedText;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Interaction") FName InteractionTextKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Interaction") FName CompletedTextKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") FName RequiredQuest;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") TArray<FKMQuestRequirement> AccessConditions;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") bool bAllowAfterQuestCompleted=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") FName CompletionFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") FName CompletionCue;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") int32 CompletionFactValue=1;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") bool bAddCompletionFact=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") bool bPublishFactOnce=true;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") FName LockedTextKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") bool bSpeakLockedText=false;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="KillMos|Interaction") TObjectPtr<AKMStoryEditableProp> LinkedDoor;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Interaction") bool bRequiresTape=true;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Interaction") bool bOneShot=true;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Interaction",meta=(ClampMin="0.1",ClampMax="30")) float RepairSeconds=2.5f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Appearance") TObjectPtr<UStaticMesh> InteractionMesh;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Appearance") TObjectPtr<UStaticMesh> SealedMesh;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Appearance") TObjectPtr<UMaterialInterface> InteractionMaterial;
 UPROPERTY(BlueprintAssignable,Category="KillMos|Events") FKMEditableCompleted OnCompleted;
 FKMEditableBlocked OnBlocked;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="KillMos|State") bool bCompleted=false;
 UFUNCTION(BlueprintCallable,Category="KillMos") void RefreshAppearance();
 UFUNCTION(BlueprintCallable,Category="KillMos") void RestoreInteractionState(bool Completed);
 UFUNCTION(BlueprintPure,Category="KillMos") bool GetInteractionState() const { return Action==EKMEditableAction::Door ? bDoorOpen:bCompleted; }
 UFUNCTION(BlueprintCallable,Category="KillMos") void SetDoorState(bool Open,bool Instant=false) { SetDoorOpen(Open,Instant); }
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Door") bool bOpenAwayFromPlayer=false;
    // Invitations and deliveries open a destination; they must not close an already open door.
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Door") bool bOpenLinkedDoorInsteadOfToggle=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Door") bool bInitiallyOpen=false;
 bool IsIndependent() const { return PlacementRole==EKMPlacementRole::Independent; }
 bool CanRepairIndependently(const AKMStoryMode* Mode) const;
 bool CompleteRepair();
 virtual bool UseIndependently(AKMStoryMode* Mode);
 virtual FString EditablePrompt() const;
 bool QuestAllowsUse(const AKMStoryMode* Mode) const;
 void PublishQuestFact(AKMStoryMode* Mode,bool FirstCompletion);
};
