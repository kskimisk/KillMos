#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"
#include "KMQuestFlow.generated.h"
class UKMQuestFlowComponent;

UENUM(BlueprintType)
enum class EKMQuestCompare : uint8 { Equal, NotEqual, AtLeast, AtMost };
USTRUCT(BlueprintType)
struct FKMQuestRequirement
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Fact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) EKMQuestCompare Compare=EKMQuestCompare::AtLeast;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 Value=1;
};
// Stateless BP extension. Store changing state in named facts, not in this CDO.
UCLASS(Abstract,Blueprintable)
class KILLMOS_API UKMQuestCondition : public UObject
{
 GENERATED_BODY()
public:
 UFUNCTION(BlueprintNativeEvent,BlueprintPure,Category="KillMos|Quest") bool Evaluate(const UKMQuestFlowComponent* Flow) const;
 virtual bool Evaluate_Implementation(const UKMQuestFlowComponent* Flow) const { return false; }
};
USTRUCT(BlueprintType)
struct FKMQuestRow : public FTableRowBase
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 Day=1; // 0 = available across days
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Gate;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FName> Prerequisites;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bAnyPrerequisite=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> StartConditions;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> CompleteConditions;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bAnyCompleteCondition=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bRequired=true;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bAutoComplete=true;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName SkipWhenFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName BypassWhenFact; // satisfies dependencies/day without hiding an optional activity
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ObjectiveKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FString ObjectiveFallback;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ObjectiveHintKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,meta=(ClampMin="0.0",Units="s")) float ObjectiveHintDelay=0.f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName JournalEntryKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 ObjectivePriority=0;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TSubclassOf<UKMQuestCondition> StartConditionBP;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TSubclassOf<UKMQuestCondition> CompleteConditionBP;
};
UCLASS(BlueprintType)
class KILLMOS_API UKMQuestDefinition : public UDataAsset
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,BlueprintReadOnly) FName FlowId;
 UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="1")) int32 Revision=1;
 UPROPERTY(EditAnywhere,BlueprintReadOnly) TObjectPtr<UDataTable> QuestTable;
};
USTRUCT(BlueprintType)
struct FKMQuestSnapshot
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadWrite,SaveGame) FName FlowId;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,SaveGame) int32 Revision=0;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,SaveGame) int32 Day=1;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,SaveGame) TArray<FName> Completed;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,SaveGame) TMap<FName,int32> Facts;
};
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FKMQuestEvent,FName,QuestId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FKMQuestRestored);

UCLASS(ClassGroup=(KillMos),meta=(BlueprintSpawnableComponent))
class KILLMOS_API UKMQuestFlowComponent : public UActorComponent
{
 GENERATED_BODY()
public:
 UKMQuestFlowComponent();
 UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="KillMos|Quest") TObjectPtr<UKMQuestDefinition> Definition;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Quest") int32 LocalDay=1;
 UPROPERTY(BlueprintAssignable,Category="KillMos|Quest") FKMQuestEvent OnQuestStarted;
 UPROPERTY(BlueprintAssignable,Category="KillMos|Quest") FKMQuestEvent OnQuestCompleted;
 UPROPERTY(BlueprintAssignable,Category="KillMos|Quest") FKMQuestRestored OnRestored;
 UFUNCTION(BlueprintCallable,Category="KillMos|Quest") bool Configure(UKMQuestDefinition* NewDefinition);
 UFUNCTION(BlueprintCallable,Category="KillMos|Quest") bool ValidateDefinition(FString& Error) const;
 UFUNCTION(BlueprintCallable,Category="KillMos|Quest") void Refresh(bool BroadcastEvents=true);
 UFUNCTION(BlueprintPure,Category="KillMos|Quest") int32 GetFact(FName Fact) const;
 UFUNCTION(BlueprintCallable,Category="KillMos|Quest") bool SetFact(FName Fact,int32 Value);
 UFUNCTION(BlueprintCallable,Category="KillMos|Quest") bool AddFact(FName Fact,int32 Amount=1);
 UFUNCTION(BlueprintPure,Category="KillMos|Quest") bool IsQuestActive(FName QuestId) const;
 UFUNCTION(BlueprintPure,Category="KillMos|Quest") bool IsQuestComplete(FName QuestId) const { return Completed.Contains(QuestId); }
 UFUNCTION(BlueprintCallable,Category="KillMos|Quest") bool CompleteQuest(FName QuestId);
 UFUNCTION(BlueprintPure,Category="KillMos|Quest") bool HasGate(FName Gate) const;
 UFUNCTION(BlueprintPure,Category="KillMos|Quest") bool IsGateActive(FName Gate) const;
 UFUNCTION(BlueprintPure,Category="KillMos|Quest") bool IsDayComplete(int32 Day) const;
 UFUNCTION(BlueprintPure,Category="KillMos|Quest") FString Objective() const;
 void AppendJournalEntries(TArray<FName>& Entries) const;
 UFUNCTION(BlueprintPure,Category="KillMos|Quest") FKMQuestSnapshot CaptureSnapshot() const;
 UFUNCTION(BlueprintCallable,Category="KillMos|Quest") bool RestoreSnapshot(const FKMQuestSnapshot& Snapshot);
 UFUNCTION(BlueprintCallable,Category="KillMos|Quest") void RebuildFromWorld();
 bool Requirements(const TArray<FKMQuestRequirement>& List,bool Any=false) const;
 UFUNCTION(BlueprintPure,Category="KillMos|Quest") FString DebugSummary() const;
private:
 TSet<FName> Completed,Started;
 TMap<FName,int32> Facts;
 TMap<FName,double> HintStartTimes;
 bool bRefreshing=false,bPending=false;
 int32 Day() const;
 const FKMQuestRow* Row(FName Id) const;
 bool Skipped(const FKMQuestRow& R) const;
 bool Completion(const FKMQuestRow& R) const;
 bool Satisfied(FName Id,int32 Depth=0) const;
 bool PrerequisitesPass(const FKMQuestRow& R,int32 Depth=0) const;
 TArray<FName> OrderedIds() const;
};
