#pragma once
#include "CoreMinimal.h"
#include "KMQuestScenes.h"
#include "KMQuestDaily.generated.h"

// Reusable fact-driven portable item. Quest IDs, destinations and text live in BP/DT/CSV.
UCLASS(Blueprintable)
class KILLMOS_API AKMQuestPortableItem : public AKMStoryEditableProp
{
 GENERATED_BODY()
public:
 AKMQuestPortableItem();
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable") FName AvailableFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable") FName HeldFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable") FName DeliveredFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable") FName ReturnedFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable") FName ReturnRequestFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable") FName ReturnReadyFact;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="Portable") TObjectPtr<AActor> ReturnAnchor;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable") FName AttachWhenFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable") FName AttachedFact;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="Portable") TObjectPtr<AActor> AttachParent;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="Portable") TObjectPtr<AActor> AttachAnchor;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable") FName DropTextKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable") float ReturnDistance=180;
 UPROPERTY(EditAnywhere,Category="Portable") bool bShowInHands=false;
 UFUNCTION(BlueprintPure) bool IsCarried() const;
 UFUNCTION(BlueprintCallable) bool Drop();
 UFUNCTION(BlueprintCallable) bool PlaceAt(AActor* Anchor);
 // Hand the item to the player from a scripted scene (e.g. a clerk), bypassing the pick-up quest gate.
 UFUNCTION(BlueprintCallable) bool GiveToPlayer();
 virtual bool UseIndependently(AKMStoryMode* Mode) override;
 virtual FString EditablePrompt() const override;
 virtual void BeginPlay() override;
 virtual void Tick(float Dt) override;
private:
 bool bAttached=false;
 FRotator FloorRotation;
};

UCLASS(Blueprintable)
class KILLMOS_API AKMQuestPortablePlace : public AKMQuestConversation
{
 GENERATED_BODY()
public:
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="Portable") TObjectPtr<AKMQuestPortableItem> Item;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite,Category="Portable") TObjectPtr<AActor> PlacementAnchor;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable") FName PlacedFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable") FName PlacementCue;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable",meta=(ClampMin="0")) int32 PlacementPayWon=0;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Portable") FName PlacementPayReceiptKey;
 virtual bool UseIndependently(AKMStoryMode* Mode) override;
};

UCLASS(Blueprintable)
class KILLMOS_API AKMQuestFactRelay : public AActor
{
 GENERATED_BODY()
public:
 AKMQuestFactRelay();
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> Conditions;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Fact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 Value=1;
 virtual void Tick(float Dt) override;
private:
 bool bPublished=false;
};

// One-shot authored door change, e.g. a resident opening their own door to leave.
UCLASS(Blueprintable)
class KILLMOS_API AKMQuestDoorSignal : public AActor
{
 GENERATED_BODY()
public:
 AKMQuestDoorSignal();
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> Conditions;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TObjectPtr<AKMStoryEditableProp> Door;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bOpen=true;
 virtual void Tick(float Dt) override;
private:
 bool bApplied=false;
};
