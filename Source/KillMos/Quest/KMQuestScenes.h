#pragma once
#include "CoreMinimal.h"
#include "KMCommuteAuthoring.h"
#include "KMQuestFlow.h"
#include "KMQuestScenes.generated.h"

USTRUCT(BlueprintType)
struct FKMQuestReply
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName LabelKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FName> ReplyKeys;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Fact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 Value=1;
};

UCLASS(Blueprintable)
class KILLMOS_API AKMQuestChoice : public AKMQuestConversation
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName QuestionKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName SelectedFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestReply> Replies;
 bool WaitingForChoice() const { return Selected==INDEX_NONE; }
 virtual bool Select(AKMStoryMode* Mode,int32 Index);
 virtual FString QuestionText(const AKMStoryMode* Mode) const;
 virtual FString OptionText(const AKMStoryMode* Mode,int32 Index) const;
 virtual bool UseIndependently(AKMStoryMode* Mode) override;
private:
 int32 Selected=INDEX_NONE;
};

USTRUCT(BlueprintType)
struct FKMShopOffer
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ItemId;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName NameKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,meta=(ClampMin="1")) int32 Price=1000;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FName> ReceiptKeys;
 // Set to 1 once this item is bought (e.g. a cup ramen that counts as Monday's lunch).
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName PurchaseFact;
};
// Small repeatable checkout. Income policy and story progression are not owned here.
UCLASS(Blueprintable)
class KILLMOS_API AKMQuestShop : public AKMQuestChoice
{
 GENERATED_BODY()
public:
 AKMQuestShop();
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMShopOffer> Offers;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,meta=(ClampMin="0")) int32 StartingCash=10000;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName BalanceFormatKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName CancelKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName CancelReplyKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName InsufficientKey;
 virtual bool UseIndependently(AKMStoryMode* Mode) override;
 virtual bool Select(AKMStoryMode* Mode,int32 Index) override;
 FString BalanceText(const AKMStoryMode* Mode) const;
 TOptional<int32> RecordPurchase(FName ItemId,int32 Price,bool bCoverShortfall=false);
 virtual FString QuestionText(const AKMStoryMode* Mode) const override;
 virtual FString OptionText(const AKMStoryMode* Mode,int32 Index) const override;
private:
 bool bInsufficient=false;
};

UCLASS(Blueprintable)
class KILLMOS_API AKMQuestPhysicalAction : public AKMQuestConversation
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float HoldSeconds=0;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bRetainHoldProgressOnInterrupt=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName HoldingFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bRequiresStrike=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName MissKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ActionCue;
 virtual bool UseIndependently(AKMStoryMode* Mode) override;
 virtual void Tick(float Dt) override;
 virtual FString EditablePrompt() const override;
 bool Strike(AKMStoryMode* Mode);
private:
 float Held=0;
 bool bHolding=false;
 void EndHold(AKMStoryMode* Mode);
};

USTRUCT(BlueprintType)
struct FKMQuestPose
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> Conditions;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FVector Offset=FVector::ZeroVector;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float Seconds=.65f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bVisible=true;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bCollision=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ReachedFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Cue;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Caption;
};

UCLASS(Blueprintable)
class KILLMOS_API AKMQuestMotion : public AActor
{
 GENERATED_BODY()
public:
 AKMQuestMotion();
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TObjectPtr<AActor> Target;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestPose> Poses;
 virtual void BeginPlay() override;
 virtual void Tick(float Dt) override;
private:
 FVector Origin=FVector::ZeroVector;
 FVector Start=FVector::ZeroVector;
 int32 Active=INDEX_NONE;
 float Elapsed=0;
 bool bArrived=false;
};

UCLASS(Blueprintable)
class KILLMOS_API AKMQuestEnding : public AKMQuestConversation
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName EndingId;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName TitleKey;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TObjectPtr<AActor> FinalView;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bShowFinalViewDuringDialogue=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName FinalCue;
 virtual void Tick(float Dt) override;
 virtual bool UseIndependently(AKMStoryMode* Mode) override;
};
